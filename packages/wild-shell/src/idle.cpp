#include "idle.h"

#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <qpa/qplatformnativeinterface.h>

static void *nativeResource(const char *name, QScreen *screen = nullptr)
{
    QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
    if (!native) {
        return nullptr;
    }
    return screen ? native->nativeResourceForScreen(name, screen) : native->nativeResourceForIntegration(name);
}

IdleNotifier::IdleNotifier()
    : QWaylandClientExtensionTemplate<IdleNotifier>(1)
{
    initialize();
}

IdleNotifier::~IdleNotifier()
{
    if (isActive()) {
        destroy();
    }
}

IdleNotification *IdleNotifier::watch(int timeoutMs, QObject *parent)
{
    auto *seat = static_cast<struct ::wl_seat *>(nativeResource("wl_seat"));
    if (!isActive() || !seat || timeoutMs <= 0) {
        return nullptr;
    }
    return new IdleNotification(get_idle_notification(uint32_t(timeoutMs), seat), parent);
}

IdleNotification::IdleNotification(struct ::ext_idle_notification_v1 *object, QObject *parent)
    : QObject(parent)
    , QtWayland::ext_idle_notification_v1(object)
{
}

IdleNotification::~IdleNotification()
{
    destroy();
}

// Asks for one change at a time and waits for the compositor to confirm it
// before the next, so quick presses of the power key reach the compositor
// in order and the last one wins.
class OutputPowerManager::OutputPower : public QtWayland::zwlr_output_power_v1
{
public:
    explicit OutputPower(struct ::zwlr_output_power_v1 *object)
        : QtWayland::zwlr_output_power_v1(object)
    {
        m_answer.setSingleShot(true);
        QObject::connect(&m_answer, &QTimer::timeout, [this] {
            // No answer in time counts as done.
            if (m_waiting) {
                m_waiting = false;
                m_mode = m_sent;
            }
            pump();
        });
    }
    ~OutputPower() override { destroy(); }

    void want(bool on)
    {
        m_want = on ? ZWLR_OUTPUT_POWER_V1_MODE_ON : ZWLR_OUTPUT_POWER_V1_MODE_OFF;
        pump();
    }

protected:
    // Sent once when the object is made, then after every change.
    void zwlr_output_power_v1_mode(uint32_t mode) override
    {
        m_known = true;
        m_mode = mode;
        m_waiting = false;
        m_answer.stop();
        pump();
    }

    void zwlr_output_power_v1_failed() override
    {
        qWarning("the compositor cannot turn this output's power on and off");
        m_failed = true;
    }

private:
    void pump()
    {
        if (m_failed || !m_known || m_waiting || m_want == m_mode) {
            return;
        }
        m_waiting = true;
        m_sent = m_want;
        set_mode(m_want);
        m_answer.start(2000);
    }

    QTimer m_answer;
    uint32_t m_want = ZWLR_OUTPUT_POWER_V1_MODE_ON;
    uint32_t m_mode = ZWLR_OUTPUT_POWER_V1_MODE_ON;
    uint32_t m_sent = ZWLR_OUTPUT_POWER_V1_MODE_ON;
    bool m_known = false;
    bool m_waiting = false;
    bool m_failed = false;
};

OutputPowerManager::OutputPowerManager()
    : QWaylandClientExtensionTemplate<OutputPowerManager>(1)
{
    initialize();
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        delete m_outputs.take(screen);
    });
}

OutputPowerManager::~OutputPowerManager()
{
    qDeleteAll(m_outputs);
    m_outputs.clear();
    if (isActive()) {
        destroy();
    }
}

bool OutputPowerManager::setOn(bool on)
{
    if (!isActive()) {
        return false;
    }
    bool any = false;
    for (QScreen *screen : QGuiApplication::screens()) {
        OutputPower *power = m_outputs.value(screen);
        if (!power) {
            auto *output = static_cast<struct ::wl_output *>(nativeResource("output", screen));
            if (!output) {
                continue;
            }
            power = new OutputPower(get_output_power(output));
            m_outputs.insert(screen, power);
        }
        power->want(on);
        any = true;
    }
    return any;
}
