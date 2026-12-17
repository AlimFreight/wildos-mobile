#include "shellstate.h"

#include <QRegion>
#include <QWindow>

static const QStringList VOLUME_KEYS = {
    QStringLiteral("XF86AudioRaiseVolume"),
    QStringLiteral("XF86AudioLowerVolume"),
    QStringLiteral("XF86AudioMute"),
};

ShellState::ShellState()
    : QWaylandClientExtensionTemplate<ShellState>(7)
{
    connect(this, &QWaylandClientExtension::activeChanged, this, [this] {
        if (isActive()) {
            bound();
        }
    });
    initialize();
}

void ShellState::bound()
{
    if (m_wantUp) {
        set_shell_state(shell_state_up);
    }
    if (!m_keys) {
        QStringList keys = VOLUME_KEYS;
        // Emulator images: the Super key is the emulator's Home button, as
        // in Android's emulator; a mouse makes the home bar fiddly.
        if (qEnvironmentVariable("WILD_WAKE_ON_INPUT") == "1" || qEnvironmentVariable("WILD_SHELL_TEST") == "1") {
            keys << QStringLiteral("Super_L") << QStringLiteral("Super_R");
        }
        m_keys = new KeyGrabber(get_keyboard_event(), keys);
        m_keys->setParent(this);
        connect(m_keys, &KeyGrabber::activated, this, [this](const QString &name) {
            if (!m_keyFilter || !m_keyFilter(name, true)) {
                emit accelerator(name);
            }
        });
        connect(m_keys, &KeyGrabber::released, this, [this](const QString &name) {
            if (m_keyFilter) {
                m_keyFilter(name, false);
            }
        });
    }
}

void ShellState::reportUp()
{
    m_wantUp = true;
    if (isActive()) {
        set_shell_state(shell_state_up);
    }
}

void ShellState::setInputRegion(QWindow *window, const QRectF &rect)
{
    if (!window) {
        return;
    }
    window->setMask(rect.isEmpty() ? QRegion() : QRegion(rect.toAlignedRect()));
}

KeyGrabber::KeyGrabber(struct ::phosh_private_keyboard_event *object, const QStringList &accelerators)
    : QtWayland::phosh_private_keyboard_event(object)
{
    for (const QString &accelerator : accelerators) {
        grab_accelerator_request(accelerator);
    }
}

KeyGrabber::~KeyGrabber()
{
    destroy();
}

void KeyGrabber::phosh_private_keyboard_event_grab_success_event(const QString &accelerator, uint32_t actionId)
{
    m_actions.insert(actionId, accelerator);
}

void KeyGrabber::phosh_private_keyboard_event_grab_failed_event(const QString &accelerator, uint32_t error)
{
    qWarning("could not take the %s key from the compositor (error %u)", qPrintable(accelerator), error);
}

void KeyGrabber::phosh_private_keyboard_event_accelerator_activated_event(uint32_t actionId, uint32_t)
{
    const QString name = m_actions.value(actionId);
    if (!name.isEmpty()) {
        emit activated(name);
    }
}

void KeyGrabber::phosh_private_keyboard_event_accelerator_released_event(uint32_t actionId, uint32_t)
{
    const QString name = m_actions.value(actionId);
    if (!name.isEmpty()) {
        emit released(name);
    }
}
