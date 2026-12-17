#pragma once

#include <QDBusObjectPath>
#include <QJsonObject>
#include <QObject>
#include <QString>

// One GeoClue client for as long as an app watches its location
// (Wild.Platform Location.watch). GeoClue is asked as the app (its desktop
// id), with the accuracy and the smallest time between updates the app
// wants; each update comes back as {latitude, longitude, accuracy, speed,
// heading, altitude, timestamp}.
class LocationWatch : public QObject
{
    Q_OBJECT
public:
    explicit LocationWatch(const QString &appId, QObject *parent = nullptr);
    ~LocationWatch() override;

    // accuracy: exact, street, city or country. intervalMs: the least time
    // between updates. False if GeoClue is not there or refused.
    bool start(const QString &accuracy, int intervalMs);
    void stop();

    // The last fix GeoClue gave, or an empty object.
    QJsonObject current() const;

    // GeoClue's level for an accuracy name.
    static uint level(const QString &accuracy);

signals:
    void updated(const QJsonObject &fix);

private slots:
    void onLocationUpdated(const QDBusObjectPath &oldPath, const QDBusObjectPath &newPath);

private:
    QJsonObject read(const QString &locationPath) const;

    QString m_appId;
    QString m_client;
};
