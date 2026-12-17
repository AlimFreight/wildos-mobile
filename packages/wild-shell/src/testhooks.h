// Development only: gestures the emulator cannot make (it has one pointer
// and no accelerometer), injected over D-Bus so tests/emu can check what
// the shell does with them. Off unless WILD_SHELL_TEST=1, which only the
// qemu device overlays set; on a phone nothing is registered.
//
//   gdbus call --session --dest org.wildos.Shell.Test \
//       --object-path /org/wildos/Shell/Test \
//       --method org.wildos.Shell.Test.TwoFingerPull
#pragma once

#include <QObject>

class Rotation;

class TestHooks : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Shell.Test")
    Q_PROPERTY(bool enabled READ enabled CONSTANT)
public:
    TestHooks(Rotation *rotation, QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }

public slots:
    // A two-finger pull from the top edge, released past the threshold.
    Q_SCRIPTABLE void TwoFingerPull();
    // The accelerometer reporting this orientation ("normal", "left-up",
    // "right-up", "bottom-up", or "" for none).
    Q_SCRIPTABLE void SetOrientation(const QString &orientation);

signals:
    void twoFingerPull();

private:
    Rotation *m_rotation;
    bool m_enabled = false;
};
