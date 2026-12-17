// Emergency location (Settings > Safety and emergency > Emergency location):
// Advanced Mobile Location, ETSI TS 103 625. When a call to an emergency
// number is placed, the phone finds where it is and texts it to that same
// number in AML's format, which networks that take AML (the UK and much of
// Europe) pass to the emergency service. It is sent only then, and only to
// the emergency number.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QGeoPositionInfo>
#include <QPointer>

class Modem;
class QGeoPositionInfoSource;

class EmergencyLocation : public QObject
{
    Q_OBJECT
public:
    explicit EmergencyLocation(Modem *modem, QObject *parent = nullptr);

    static bool isEmergencyNumber(const QString &number);
    // A call to number was just placed.
    void callPlaced(const QString &number);

private:
    void send(const QGeoPositionInfo &fix, const QString &method);

    Modem *m_modem;
    QString m_number;
    QPointer<QGeoPositionInfoSource> m_source;
    bool m_sent = false;
    QGeoPositionInfo m_last;
};
