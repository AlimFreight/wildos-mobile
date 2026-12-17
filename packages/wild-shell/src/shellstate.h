// Phoc's private protocol: tells Phoc the shell is up (until it hears this,
// Phoc keeps its start-up spinner over the screen) and delivers the
// hardware keys the shell handles itself, such as the volume keys.
#pragma once

#include <QObject>
#include <functional>
#include <QHash>
#include <QRectF>
#include <QtWaylandClient/QWaylandClientExtension>

// The private protocol refers to screencopy frames, declared here.
#include "wayland-wlr-screencopy-unstable-v1-client-protocol.h"
#include "qwayland-phosh-private.h"

class QWindow;
class KeyGrabber;

class ShellState
    : public QWaylandClientExtensionTemplate<ShellState>,
      public QtWayland::phosh_private
{
    Q_OBJECT
public:
    ShellState();
    // Reports "up" as soon as the compositor's global is bound.
    void reportUp();

    // Limits where a window takes touches, so the transparent part of a
    // small floating surface (the volume HUD) does not block the app below.
    // An empty rectangle takes the whole window again.
    Q_INVOKABLE void setInputRegion(QWindow *window, const QRectF &rect);

    // Sees the volume keys first, pressed and released; returning true keeps
    // a press from accelerator() (Power holds volume down back for a
    // moment, for the screenshot chord).
    void setKeyFilter(std::function<bool(const QString &, bool)> filter) { m_keyFilter = std::move(filter); }

signals:
    // An accelerator the shell grabbed (Super_L and Super_R on emulator
    // images too): XF86AudioRaiseVolume,
    // XF86AudioLowerVolume or XF86AudioMute.
    void accelerator(const QString &name);

private:
    void bound();

    bool m_wantUp = false;
    KeyGrabber *m_keys = nullptr;
    std::function<bool(const QString &, bool)> m_keyFilter;
};

class KeyGrabber : public QObject, public QtWayland::phosh_private_keyboard_event
{
    Q_OBJECT
public:
    KeyGrabber(struct ::phosh_private_keyboard_event *object, const QStringList &accelerators);
    ~KeyGrabber() override;

signals:
    void activated(const QString &name);
    // The key let go (protocol version 7), for holds and chords.
    void released(const QString &name);

protected:
    void phosh_private_keyboard_event_grab_success_event(const QString &accelerator, uint32_t actionId) override;
    void phosh_private_keyboard_event_grab_failed_event(const QString &accelerator, uint32_t error) override;
    void phosh_private_keyboard_event_accelerator_activated_event(uint32_t actionId, uint32_t timestamp) override;
    void phosh_private_keyboard_event_accelerator_released_event(uint32_t actionId, uint32_t timestamp) override;

private:
    QHash<uint32_t, QString> m_actions;
};
