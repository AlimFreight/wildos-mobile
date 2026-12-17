#include "rotation.h"
#include "dbusasync.h"

#include <QDBusConnection>
#include <QLoggingCategory>

using namespace DBusAsync;

Q_LOGGING_CATEGORY(lcRotation, "wild.shell.rotation")

static const QString SENSORS = "net.hadess.SensorProxy";
static const QString SENSORS_PATH = "/net/hadess/SensorProxy";

// wl_output transforms for iio-sensor-proxy's orientations, as Phosh sets
// them: the picture turns against the phone so it stays upright.
static const QStringList kOrientations = {"normal", "left-up", "bottom-up", "right-up"};

class OutputHead : public QtWayland::zwlr_output_head_v1
{
public:
    explicit OutputHead(struct ::zwlr_output_head_v1 *head) : QtWayland::zwlr_output_head_v1(head) {}
    ~OutputHead() override
    {
        if (isInitialized() && zwlr_output_head_v1_get_version(object()) >= 3) {
            release();
        }
    }

    QString name;
    bool enabled = false;
    int transform = 0;
    std::function<void(OutputHead *)> onFinished;

protected:
    void zwlr_output_head_v1_name(const QString &value) override { name = value; }
    void zwlr_output_head_v1_enabled(int32_t value) override { enabled = value; }
    void zwlr_output_head_v1_transform(int32_t value) override { transform = value; }
    void zwlr_output_head_v1_finished() override
    {
        if (onFinished) {
            onFinished(this);
        }
    }
};

// One configuration sent to the compositor; it goes once answered.
class OutputConfiguration : public QtWayland::zwlr_output_configuration_v1
{
public:
    explicit OutputConfiguration(struct ::zwlr_output_configuration_v1 *c)
        : QtWayland::zwlr_output_configuration_v1(c) {}
    ~OutputConfiguration() override { destroy(); }

protected:
    void zwlr_output_configuration_v1_succeeded() override
    {
        qCInfo(lcRotation, "rotation applied");
        delete this;
    }
    void zwlr_output_configuration_v1_failed() override
    {
        qCWarning(lcRotation, "the compositor refused the rotation");
        delete this;
    }
    // The outputs changed under it; the next request starts afresh.
    void zwlr_output_configuration_v1_cancelled() override { delete this; }
};

OutputManager::OutputManager()
    : QWaylandClientExtensionTemplate<OutputManager>(2)
{
    initialize();
}

OutputManager::~OutputManager()
{
    qDeleteAll(heads);
}

void OutputManager::zwlr_output_manager_v1_head(struct ::zwlr_output_head_v1 *object)
{
    auto *head = new OutputHead(object);
    head->onFinished = [this](OutputHead *h) {
        heads.removeAll(h);
        delete h;
        emit changed();
    };
    heads.append(head);
}

void OutputManager::zwlr_output_manager_v1_done(uint32_t value)
{
    serial = value;
    emit changed();
}

static OutputHead *builtIn(const QList<OutputHead *> &heads);

Rotation::Rotation(QObject *parent)
    : QObject(parent)
    , m_outputs(new OutputManager)
{
    m_outputs->setParent(this);
    connect(m_outputs, &OutputManager::changed, this, &Rotation::changed);
    // A turn asked for while the screen was off is made as it comes back.
    connect(m_outputs, &OutputManager::changed, this, [this] {
        const OutputHead *target = builtIn(m_outputs->heads);
        if (m_pending >= 0 && target && target->enabled) {
            const QString orientation = kOrientations.value(m_pending);
            m_pending = -1;
            rotateTo(orientation);
        }
    });
    connect(m_outputs, &OutputManager::activeChanged, this, &Rotation::changed);
    QDBusConnection::systemBus().connect(SENSORS, SENSORS_PATH, PROPS, "PropertiesChanged", this,
                                         SLOT(sensorChanged(QString, QVariantMap, QStringList)));
    readSensor();
}

bool Rotation::available() const
{
    return m_outputs->isActive() && !m_outputs->heads.isEmpty();
}

// The lit screen; with the screen off, phoc reports its head disabled, so
// the first head, which on a phone is the built-in panel.
static OutputHead *builtIn(const QList<OutputHead *> &heads)
{
    for (OutputHead *h : heads) {
        if (h->enabled) {
            return h;
        }
    }
    return heads.isEmpty() ? nullptr : heads.first();
}

QString Rotation::applied() const
{
    const OutputHead *h = builtIn(m_outputs->heads);
    return h ? kOrientations.value(h->transform & 3, "normal") : QStringLiteral("normal");
}

void Rotation::readSensor()
{
    getAll(QDBusConnection::systemBus(), SENSORS, SENSORS_PATH, SENSORS, this, [this](const QVariantMap &p) {
        m_hasSensor = p.value("HasAccelerometer", false).toBool();
        const QString o = p.value("AccelerometerOrientation").toString();
        m_orientation = kOrientations.contains(o) && m_claimed ? o : QString();
        emit changed();
    }, false);
}

void Rotation::sensorChanged(const QString &, const QVariantMap &props, const QStringList &)
{
    if (props.contains("HasAccelerometer")) {
        m_hasSensor = props.value("HasAccelerometer").toBool();
        if (m_hasSensor && (m_watching || m_motion) && !m_claimed) {
            claim(true);
        }
    }
    if (props.contains("AccelerometerOrientation")) {
        const QString o = props.value("AccelerometerOrientation").toString();
        m_orientation = kOrientations.contains(o) && m_claimed ? o : QString();
        qCInfo(lcRotation, "orientation %s", qPrintable(o));
    }
    emit changed();
}

void Rotation::setWatching(bool on)
{
    if (on == m_watching) {
        return;
    }
    m_watching = on;
    emit watchingChanged();
    claim(m_watching || m_motion);
}

void Rotation::setMotionWatch(bool on)
{
    if (on == m_motion) {
        return;
    }
    m_motion = on;
    claim(m_watching || m_motion);
}

void Rotation::claim(bool on)
{
    if (on == m_claimed) {
        return;
    }
    m_claimed = on;
    call(QDBusConnection::systemBus(), SENSORS, SENSORS_PATH, SENSORS,
         on ? "ClaimAccelerometer" : "ReleaseAccelerometer", {}, this,
         [this](const QDBusMessage &) { readSensor(); }, false);
    if (!on) {
        m_orientation.clear();
        emit changed();
    }
}

void Rotation::setTestOrientation(const QString &orientation)
{
    m_hasSensor = true;
    m_orientation = kOrientations.contains(orientation) ? orientation : QString();
    emit changed();
}

void Rotation::rotateTo(const QString &orientation)
{
    const int transform = kOrientations.indexOf(orientation);
    OutputHead *target = builtIn(m_outputs->heads);
    if (transform < 0) {
        return;
    }
    // The screen is off and its output with it, or the shell has only just
    // started and has not heard of the outputs yet: a configuration cannot
    // turn a disabled output, and the screen came back on still turned (the
    // lock screen sideways after locking from a landscape app). Kept for
    // when it is enabled.
    if (!target || !m_outputs->isActive() || !target->enabled) {
        m_pending = transform;
        return;
    }
    m_pending = -1;
    if (target->transform == transform) {
        return;
    }
    qCInfo(lcRotation, "rotating to %s", qPrintable(orientation));
    auto *config = new OutputConfiguration(m_outputs->create_configuration(m_outputs->serial));
    // Every head has to be named in a configuration, or it is turned off.
    for (OutputHead *h : std::as_const(m_outputs->heads)) {
        if (!h->enabled) {
            config->disable_head(h->object());
            continue;
        }
        auto *head = config->enable_head(h->object());
        if (h == target) {
            zwlr_output_configuration_head_v1_set_transform(head, transform);
        }
        zwlr_output_configuration_head_v1_destroy(head);
    }
    config->apply();
}
