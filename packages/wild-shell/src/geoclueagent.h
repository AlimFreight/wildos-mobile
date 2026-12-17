// The shell as GeoClue's agent. GeoClue answers no app until an agent for
// the person's session has registered, so without one every location
// request hung and the GPS never started (Maps' locate, 2026-11-28). The
// asking is done before GeoClue is reached: apps only get a location
// through wild-apps' broker, which asks the person first (docs/platform.md),
// so the agent only applies the quick controls' Location switch.
#pragma once

#include <QDBusContext>
#include <QObject>

class System;
class QDBusServiceWatcher;

class GeoClueAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.GeoClue2.Agent")
    Q_PROPERTY(uint MaxAccuracyLevel READ maxAccuracyLevel)
public:
    explicit GeoClueAgent(System *system, QObject *parent = nullptr);

    uint maxAccuracyLevel() const;

public slots:
    bool AuthorizeApp(const QString &desktopId, uint requestedAccuracyLevel, uint &allowedAccuracyLevel);

private:
    void registerWithGeoClue();
    void announceAccuracy();

    System *m_system;
    QDBusServiceWatcher *m_watcher;
    uint m_lastLevel = 0;
};
