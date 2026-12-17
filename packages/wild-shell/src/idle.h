// The compositor's side of screen power: when the person last touched the
// phone (ext-idle-notify-v1) and turning the display off and on
// (wlr-output-power-management-unstable-v1). Phoc and wild-compositor
// provide both; Power (power.h) decides when to use them.
#pragma once

#include <QHash>
#include <QObject>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-ext-idle-notify-v1.h"
#include "qwayland-wlr-output-power-management-unstable-v1.h"

class IdleNotification;
class QScreen;

class IdleNotifier
    : public QWaylandClientExtensionTemplate<IdleNotifier>,
      public QtWayland::ext_idle_notifier_v1
{
    Q_OBJECT
public:
    IdleNotifier();
    ~IdleNotifier() override;

    // Reports idled after timeoutMs without input, and resumed at the next
    // input. Null until the compositor's global is bound.
    IdleNotification *watch(int timeoutMs, QObject *parent);
};

class IdleNotification : public QObject, public QtWayland::ext_idle_notification_v1
{
    Q_OBJECT
public:
    IdleNotification(struct ::ext_idle_notification_v1 *object, QObject *parent);
    ~IdleNotification() override;

signals:
    void idled();
    void resumed();

protected:
    void ext_idle_notification_v1_idled() override { emit idled(); }
    void ext_idle_notification_v1_resumed() override { emit resumed(); }
};

class OutputPowerManager
    : public QWaylandClientExtensionTemplate<OutputPowerManager>,
      public QtWayland::zwlr_output_power_manager_v1
{
    Q_OBJECT
public:
    OutputPowerManager();
    ~OutputPowerManager() override;

    // Every output on or off. Returns false if the compositor cannot do it.
    bool setOn(bool on);

private:
    class OutputPower;
    QHash<QScreen *, OutputPower *> m_outputs;
};
