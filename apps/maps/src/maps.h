#pragma once

// Wild OS Maps' bridge to the CoMaps engine (Framework): search, the place
// card, directions and turn by turn, saved places and offline regions, as
// plain properties and calls for QML. Everything runs on the GUI thread;
// CoMaps posts its callbacks there.

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <vector>

class Framework;
class Speech;
class DevLocation;

namespace search
{
class Result;
}

class Maps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY resultsChanged)
    Q_PROPERTY(QString searchedFor READ searchedFor NOTIFY resultsChanged)

    Q_PROPERTY(bool placeOpen READ placeOpen NOTIFY placeChanged)
    Q_PROPERTY(QVariantMap place READ place NOTIFY placeChanged)

    // idle, building, ready, failed
    Q_PROPERTY(QString routeState READ routeState NOTIFY routeChanged)
    Q_PROPERTY(QString routeMode READ routeMode NOTIFY routeChanged)
    Q_PROPERTY(QString routeError READ routeError NOTIFY routeChanged)
    Q_PROPERTY(QVariantMap routeSummary READ routeSummary NOTIFY routeChanged)
    Q_PROPERTY(bool navigating READ navigating NOTIFY routeChanged)
    Q_PROPERTY(QVariantMap guidance READ guidance NOTIFY guidanceChanged)

    Q_PROPERTY(bool hasPosition READ hasPosition NOTIFY positionChanged)
    // none, follow, followRotate (CoMaps' my position modes, simplified)
    Q_PROPERTY(QString positionMode READ positionMode NOTIFY positionChanged)
    // Development only: a simulated position, never real (see devlocation.h).
    Q_PROPERTY(bool simulatedLocation READ simulatedLocation CONSTANT)

    Q_PROPERTY(QVariantList saved READ saved NOTIFY savedChanged)

    Q_PROPERTY(QVariantMap suggestedRegion READ suggestedRegion NOTIFY regionsChanged)
    Q_PROPERTY(qint64 downloadedBytes READ downloadedBytes NOTIFY regionsChanged)
    Q_PROPERTY(QString mapServer READ mapServer CONSTANT)
    Q_PROPERTY(QString dataVersion READ dataVersion CONSTANT)

    Q_PROPERTY(bool voice READ voice WRITE setVoice NOTIFY voiceChanged)
    Q_PROPERTY(bool voiceAvailable READ voiceAvailable CONSTANT)

public:
    explicit Maps(QObject *parent = nullptr);
    ~Maps() override;

    static Framework &framework();
    static Maps *instance();
    static void createFramework();
    static void destroyFramework();

    // The map view calls this once the engine draws.
    void mapReady();

    QVariantList results() const { return m_results; }
    bool searching() const { return m_searching; }
    QString searchedFor() const { return m_searchedFor; }
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void showResult(int index);

    bool placeOpen() const { return m_placeOpen; }
    QVariantMap place() const { return m_place; }
    Q_INVOKABLE void closePlace();
    Q_INVOKABLE void copyPlace();
    Q_INVOKABLE void copyCoordinates();
    // A phone number or web address, opened by the phone outside the
    // sandbox through the desktop portal.
    Q_INVOKABLE void openExternally(const QString &uri);

    QString routeState() const { return m_routeState; }
    QString routeMode() const { return m_routeMode; }
    QString routeError() const { return m_routeError; }
    QVariantMap routeSummary() const { return m_routeSummary; }
    bool navigating() const { return m_navigating; }
    QVariantMap guidance() const { return m_guidance; }
    // car, walk, bike: from where the phone is to the open place.
    Q_INVOKABLE void routeTo(const QString &mode);
    Q_INVOKABLE void setRouteMode(const QString &mode);
    Q_INVOKABLE void startNavigation();
    Q_INVOKABLE void endRoute();
    Q_INVOKABLE void showWholeRoute();

    bool hasPosition() const { return m_hasPosition; }
    QString positionMode() const { return m_positionMode; }
    bool simulatedLocation() const;
    // A fix from the platform's broker (Wild.Platform Location).
    Q_INVOKABLE void setPosition(double latitude, double longitude, double accuracy);
    Q_INVOKABLE void positionUnavailable();
    Q_INVOKABLE void nextPositionMode();
    Q_INVOKABLE void startSimulatedLocation();

    QVariantList saved() const { return m_saved; }
    Q_INVOKABLE void togglePlaceSaved();
    Q_INVOKABLE void showSaved(const QString &id);
    Q_INVOKABLE void removeSaved(const QString &id);

    // Offline regions. A region is {id, name, size, sizeText, state,
    // progress, group}; state is absent, queued, downloading, ready,
    // update or failed.
    Q_INVOKABLE QVariantList regions(const QString &parent) const;
    Q_INVOKABLE QVariantMap region(const QString &id) const;
    // Every single map on the phone or on its way, the world maps included.
    Q_INVOKABLE QVariantList downloadedRegions() const;
    Q_INVOKABLE void download(const QString &id);
    Q_INVOKABLE void removeRegion(const QString &id);
    Q_INVOKABLE void cancelDownload(const QString &id);
    // Asks CoMaps for newer maps, unless it was asked in the last seconds given.
    Q_INVOKABLE void checkForUpdates(int notWithinSeconds = 3600);
    QVariantMap suggestedRegion() const { return m_suggestedRegion; }
    qint64 downloadedBytes() const;
    QString mapServer() const;
    QString dataVersion() const;

    bool voice() const { return m_voice; }
    void setVoice(bool on);
    bool voiceAvailable() const;

    Q_INVOKABLE QString formatBytes(qint64 bytes) const;

signals:
    void resultsChanged();
    void placeChanged();
    void routeChanged();
    void guidanceChanged();
    void positionChanged();
    void savedChanged();
    void regionsChanged();
    void voiceChanged();
    // Something to tell the person briefly ("Saved", "Copied").
    void notice(const QString &text);
    // Navigation wants position fixes as often as the phone gives them.
    void wantsPositionChanged(bool continuous);

private:
    void updatePlace();
    void onRouteBuilt(int code);
    void updateGuidance();
    void updateSuggestedRegion();
    void reloadSaved();
    void setNavigating(bool on);
    void inhibitIdle(bool on);
    QVariantMap regionMap(const std::string &id) const;
    void retryWorldIfFailed(const std::string &id);

    std::vector<search::Result> m_rawResults;
    QVariantList m_results;
    bool m_searching = false;
    QString m_searchedFor;
    quint64 m_searchStamp = 0;

    bool m_placeOpen = false;
    QVariantMap m_place;

    QString m_routeState = "idle";
    QString m_routeMode = "car";
    QString m_routeError;
    QVariantMap m_routeSummary;
    bool m_navigating = false;
    QVariantMap m_guidance;
    double m_destLat = 0, m_destLon = 0;
    QString m_destName;

    bool m_hasPosition = false;
    QString m_positionMode = "none";

    QVariantList m_saved;
    QVariantMap m_suggestedRegion;
    QTimer m_regionCheck;

    bool m_voice = true;
    std::unique_ptr<Speech> m_speech;
    std::unique_ptr<DevLocation> m_dev;
    QString m_inhibitHandle;
    int m_storageSlot = -1;
    qint64 m_lastUpdateCheck = 0;
    int m_worldRetries = 0;
    bool m_engineRunning = false;
};
