#include "testhooks.h"
#include "rotation.h"

#include <QDBusConnection>

TestHooks::TestHooks(Rotation *rotation, QObject *parent)
    : QObject(parent)
    , m_rotation(rotation)
{
    if (qEnvironmentVariable("WILD_SHELL_TEST") != "1") {
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    m_enabled = bus.registerService("org.wildos.Shell.Test")
        && bus.registerObject("/org/wildos/Shell/Test", this, QDBusConnection::ExportScriptableSlots);
}

void TestHooks::TwoFingerPull()
{
    emit twoFingerPull();
}

void TestHooks::SetOrientation(const QString &orientation)
{
    m_rotation->setTestOrientation(orientation);
}
