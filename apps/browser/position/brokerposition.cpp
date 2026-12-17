// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

// A Qt Positioning source that asks the Wild OS runtime's broker for the
// position, so a website's location request goes through the phone's own
// permission and location services. Inside the sandbox nothing else can
// reach GeoClue (there is no system bus), and QtWebEngine reads location
// only through Qt Positioning; this plugin is the bridge.
//
// Browser asks the person first (the site's question, then the shell's
// prompt through Platform.request); the broker remembers an "Allow once"
// for exactly the next use, which is this request.

#include <QGeoPositionInfoSource>
#include <QGeoPositionInfoSourceFactory>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTimer>

class BrokerPositionSource : public QGeoPositionInfoSource
{
    Q_OBJECT
public:
    explicit BrokerPositionSource(QObject *parent)
        : QGeoPositionInfoSource(parent)
    {
    }

    void setUpdateInterval(int msec) override { QGeoPositionInfoSource::setUpdateInterval(qMax(msec, minimumUpdateInterval())); }
    QGeoPositionInfo lastKnownPosition(bool) const override { return m_last; }
    PositioningMethods supportedPositioningMethods() const override { return AllPositioningMethods; }
    int minimumUpdateInterval() const override { return 1000; }
    Error error() const override { return m_error; }

    // One position per start: the broker is asked once, never polled, so
    // a page cannot keep the phone's location running.
    void startUpdates() override { requestUpdate(0); }
    void stopUpdates() override {}

    void requestUpdate(int timeout) override
    {
        if (m_socket) {
            return;
        }
        const QByteArray path = qgetenv("WILD_BROKER");
        if (path.isEmpty()) {
            fail(AccessError);
            return;
        }
        m_socket = new QLocalSocket(this);
        connect(m_socket, &QLocalSocket::connected, this, [this] {
            const QJsonObject req{{"op", "location"},
                                  {"reason", tr("A website you allowed asked where you are.")}};
            m_socket->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
        });
        connect(m_socket, &QLocalSocket::readyRead, this, [this] {
            if (!m_socket->canReadLine()) {
                return;
            }
            const QJsonObject r = QJsonDocument::fromJson(m_socket->readLine()).object();
            finishSocket();
            if (!r.value("ok").toBool()) {
                fail(r.value("error").toString() == u"absent" ? UpdateTimeoutError : AccessError);
                return;
            }
            QGeoPositionInfo info(QGeoCoordinate(r.value("latitude").toDouble(), r.value("longitude").toDouble()),
                                  QDateTime::currentDateTimeUtc());
            info.setAttribute(QGeoPositionInfo::HorizontalAccuracy, r.value("accuracy").toDouble());
            m_last = info;
            m_error = NoError;
            emit positionUpdated(info);
        });
        connect(m_socket, &QLocalSocket::errorOccurred, this, [this] {
            finishSocket();
            fail(AccessError);
        });
        // The person may take their time over the prompt.
        QTimer::singleShot(timeout > 0 ? qMax(timeout, 60000) : 120000, m_socket, [this] {
            finishSocket();
            fail(UpdateTimeoutError);
        });
        m_socket->connectToServer(QString::fromLocal8Bit(path));
    }

private:
    void finishSocket()
    {
        if (m_socket) {
            m_socket->deleteLater();
            m_socket = nullptr;
        }
    }
    void fail(Error e)
    {
        m_error = e;
        emit errorOccurred(e);
    }

    QLocalSocket *m_socket = nullptr;
    QGeoPositionInfo m_last;
    Error m_error = NoError;
};

class BrokerPositionFactory : public QObject, public QGeoPositionInfoSourceFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.qt.position.sourcefactory/6.0" FILE "plugin.json")
    Q_INTERFACES(QGeoPositionInfoSourceFactory)
public:
    QGeoPositionInfoSource *positionInfoSource(QObject *parent, const QVariantMap &) override
    {
        return new BrokerPositionSource(parent);
    }
    QGeoSatelliteInfoSource *satelliteInfoSource(QObject *, const QVariantMap &) override { return nullptr; }
    QGeoAreaMonitorSource *areaMonitor(QObject *, const QVariantMap &) override { return nullptr; }
};

#include "brokerposition.moc"
