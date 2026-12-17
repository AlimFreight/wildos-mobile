#include "maps.h"

#include "devlocation.h"
#include "speech.h"

#include "map/everywhere_search_params.hpp"
#include "map/framework.hpp"
#include "map/routing_manager.hpp"

#include "routing/following_info.hpp"
#include "routing/routing_callbacks.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/storage.hpp"

#include "search/result.hpp"

#include "platform/distance.hpp"
#include "platform/location.hpp"
#include "platform/platform.hpp"
#include "platform/preferred_languages.hpp"
#include "platform/settings.hpp"

#include "indexer/map_style.hpp"

#include "geometry/mercator.hpp"

#include "3party/opening_hours/opening_hours.hpp"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDateTime>
#include <QGuiApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>

#include <ctime>

namespace
{
Framework *g_framework = nullptr;
Maps *g_instance = nullptr;

// The map files come from one CoMaps mirror chosen for privacy: it has the
// whole catalogue and update metadata, and its operators say it keeps no
// access logs. Setting it as the custom server also skips CoMaps' metaserver,
// which looks up each phone's country from its address. Wild OS should serve
// its own copy before release (docs/decisions.md).
constexpr char kMapServer[] = "https://cdn-fi-1.comaps.app/";

QString qs(std::string_view s)
{
    return QString::fromUtf8(s.data(), qsizetype(s.size()));
}

QString distanceText(platform::Distance const &d)
{
    return qs(d.ToString());
}

QString durationText(int seconds)
{
    const int minutes = (seconds + 30) / 60;
    if (minutes < 60) {
        return QObject::tr("%n min", nullptr, qMax(1, minutes));
    }
    const int h = minutes / 60;
    const int m = minutes % 60;
    return m == 0 ? QObject::tr("%n h", nullptr, h) : QObject::tr("%1 h %2 min").arg(h).arg(m);
}

// Hours and minutes in the phone's style; some locales' short format
// carries seconds, which an arrival time never needs.
QString clockText(const QTime &t)
{
    QString format = QLocale().timeFormat(QLocale::ShortFormat);
    format.remove(QRegularExpression(QStringLiteral("[:.]ss?")));
    return QLocale().toString(t, format);
}

QString arrivalText(int seconds)
{
    return clockText(QDateTime::currentDateTime().addSecs(seconds).time());
}

routing::RouterType routerFor(const QString &mode)
{
    if (mode == u"walk") {
        return routing::RouterType::Pedestrian;
    }
    if (mode == u"bike") {
        return routing::RouterType::Bicycle;
    }
    return routing::RouterType::Vehicle;
}

// The turn arrow the navigation banner draws.
QString turnKey(routing::turns::CarDirection d)
{
    using routing::turns::CarDirection;
    switch (d) {
    case CarDirection::TurnRight: return "right";
    case CarDirection::TurnSharpRight: return "sharpRight";
    case CarDirection::TurnSlightRight: return "slightRight";
    case CarDirection::TurnLeft: return "left";
    case CarDirection::TurnSharpLeft: return "sharpLeft";
    case CarDirection::TurnSlightLeft: return "slightLeft";
    case CarDirection::UTurnLeft: return "uturnLeft";
    case CarDirection::UTurnRight: return "uturnRight";
    case CarDirection::EnterRoundAbout:
    case CarDirection::LeaveRoundAbout:
    case CarDirection::StayOnRoundAbout: return "roundabout";
    case CarDirection::ReachedYourDestination: return "arrive";
    case CarDirection::ExitHighwayToLeft: return "exitLeft";
    case CarDirection::ExitHighwayToRight: return "exitRight";
    default: return "straight";
    }
}

QString turnKey(routing::turns::PedestrianDirection d)
{
    using routing::turns::PedestrianDirection;
    switch (d) {
    case PedestrianDirection::TurnRight: return "right";
    case PedestrianDirection::TurnLeft: return "left";
    case PedestrianDirection::ReachedYourDestination: return "arrive";
    default: return "straight";
    }
}

QString turnText(const QString &key)
{
    static const QHash<QString, QString> words = {
        {"right", QObject::tr("Turn right")},         {"sharpRight", QObject::tr("Sharp right")},
        {"slightRight", QObject::tr("Bear right")},   {"left", QObject::tr("Turn left")},
        {"sharpLeft", QObject::tr("Sharp left")},     {"slightLeft", QObject::tr("Bear left")},
        {"uturnLeft", QObject::tr("Make a U-turn")},  {"uturnRight", QObject::tr("Make a U-turn")},
        {"roundabout", QObject::tr("At the roundabout")}, {"arrive", QObject::tr("Arrive")},
        {"exitLeft", QObject::tr("Take the exit")},   {"exitRight", QObject::tr("Take the exit")},
        {"straight", QObject::tr("Continue")}};
    return words.value(key, QObject::tr("Continue"));
}

QString routeErrorText(routing::RouterResultCode code)
{
    using routing::RouterResultCode;
    switch (code) {
    case RouterResultCode::NoCurrentPosition: return QObject::tr("Your location is needed for directions.");
    case RouterResultCode::NeedMoreMaps:
    case RouterResultCode::RouteFileNotExist:
    case RouterResultCode::InconsistentMWMandRoute:
        return QObject::tr("Download the maps along the way to get directions.");
    case RouterResultCode::FileTooOld: return QObject::tr("Update your downloaded maps to get directions.");
    case RouterResultCode::StartPointNotFound: return QObject::tr("No road found near where you are.");
    case RouterResultCode::EndPointNotFound: return QObject::tr("No road found near this place.");
    default: return QObject::tr("No route found.");
    }
}

// What the opening_hours tag means right now, in words.
QString hoursNow(std::string_view raw)
{
    if (raw.empty()) {
        return {};
    }
    osmoh::OpeningHours oh{std::string(raw)};
    if (!oh.IsValid()) {
        return {};
    }
    if (oh.IsTwentyFourHours()) {
        return QObject::tr("Open 24 hours");
    }
    const time_t now = std::time(nullptr);
    const auto info = oh.GetInfo(now);
    auto at = [](time_t t) {
        return clockText(QDateTime::fromSecsSinceEpoch(t).time());
    };
    switch (info.state) {
    case osmoh::RuleState::Open:
        return info.nextTimeClosed > now && info.nextTimeClosed - now < 24 * 3600
                   ? QObject::tr("Open, closes %1").arg(at(info.nextTimeClosed))
                   : QObject::tr("Open now");
    case osmoh::RuleState::Closed:
        return info.nextTimeOpen > now && info.nextTimeOpen - now < 24 * 3600
                   ? QObject::tr("Closed, opens %1").arg(at(info.nextTimeOpen))
                   : QObject::tr("Closed now");
    default:
        return {};
    }
}

// Asks the desktop portal to open a link or number outside the sandbox.
// Qt only does this by itself under Flatpak or Snap.
void openOutside(const QString &uri)
{
    QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                    "org.freedesktop.portal.OpenURI", "OpenURI");
    m << QString() << uri << QVariantMap();
    QDBusConnection::sessionBus().asyncCall(m);
}
} // namespace

Maps::Maps(QObject *parent) : QObject(parent)
{
    g_instance = this;
    m_speech = std::make_unique<Speech>();
    m_dev = std::make_unique<DevLocation>();
    connect(m_dev.get(), &DevLocation::moved, this, [this](double lat, double lon, double bearing, double speed) {
        location::GpsInfo info;
        info.m_source = location::EUser;
        info.m_latitude = lat;
        info.m_longitude = lon;
        info.m_horizontalAccuracy = 5;
        info.m_bearing = bearing;
        info.m_speed = speed;
        info.m_timestamp = QDateTime::currentMSecsSinceEpoch() / 1000.0;
        framework().OnLocationUpdate(info);
        if (!m_hasPosition) {
            m_hasPosition = true;
            emit positionChanged();
        }
        updateGuidance();
    });

    m_regionCheck.setSingleShot(true);
    m_regionCheck.setInterval(500);
    connect(&m_regionCheck, &QTimer::timeout, this, &Maps::updateSuggestedRegion);

    Framework &fw = framework();
    fw.SetPlacePageListeners([this] { updatePlace(); },
                             [this] {
                                 m_placeOpen = false;
                                 emit placeChanged();
                             },
                             [this] { updatePlace(); }, {});

    fw.SetMyPositionModeListener([this](location::EMyPositionMode mode, bool) {
        switch (mode) {
        case location::Follow: m_positionMode = "follow"; break;
        case location::FollowAndRotate: m_positionMode = "followRotate"; break;
        default: m_positionMode = "none"; break;
        }
        emit positionChanged();
    });

    auto &rm = fw.GetRoutingManager();
    rm.SetRouteBuildingListener(
        [this](routing::RouterResultCode code, storage::CountriesSet const &) { onRouteBuilt(int(code)); });
    rm.SetTurnNotificationsLocale(languages::GetCurrentNorm());
    rm.EnableTurnNotifications(m_voice && m_speech->available());

    auto &storage = fw.GetStorage();
    m_storageSlot = storage.Subscribe([this](storage::CountryId const &id) {
                                          retryWorldIfFailed(id);
                                          emit regionsChanged();
                                          updateSuggestedRegion();
                                      },
                                      [this](storage::CountryId const &, downloader::Progress const &) {
                                          emit regionsChanged();
                                      });

    // Off screen, the engine stops drawing and its timers rest; guidance
    // carries on from the position fixes, which do not need the map drawn.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (!m_engineRunning) {
            return;
        }
        if (s == Qt::ApplicationActive) {
            framework().EnterForeground();
        } else {
            framework().EnterBackground();
        }
    });

    fw.GetBookmarkManager().SetAsyncLoadingCallbacks(
        {{}, [this] { reloadSaved(); }, {}, {}});
}

Maps::~Maps()
{
    inhibitIdle(false);
    if (m_storageSlot >= 0 && g_framework) {
        g_framework->GetStorage().Unsubscribe(m_storageSlot);
    }
    g_instance = nullptr;
}

void Maps::createFramework()
{
    std::string server = kMapServer;
    GetPlatform().SetCustomMapServerUrl(server);
    // The engine loads its saved style before anything else; only the dark
    // styles ship, so the first start must already ask for one.
    std::string style;
    if (!settings::Get("MapStyleKeyV1", style) || style.find("Dark") == std::string::npos) {
        settings::Set("MapStyleKeyV1", MapStyleToString(MapStyleDefaultDark));
    }
    g_framework = new Framework(FrameworkParams(false /* no diffs */));
}

void Maps::destroyFramework()
{
    delete g_framework;
    g_framework = nullptr;
}

Framework &Maps::framework()
{
    return *g_framework;
}

Maps *Maps::instance()
{
    return g_instance;
}

void Maps::mapReady()
{
    m_engineRunning = true;
    Framework &fw = framework();
    // The boards are dark; so is the map, to match and to save the OLED.
    fw.SwitchToMapAppearance(MapAppearance::Dark);
    fw.SwitchToMapMode(MapMode::Default);
    fw.SetViewportListener([this](ScreenBase const &) { m_regionCheck.start(); });
    fw.LoadBookmarks();
    // The world and its coastlines first: without them nothing outside a
    // downloaded region is drawn.
    auto &storage = fw.GetStorage();
    for (const char *id : {WORLD_FILE_NAME, WORLD_COASTS_FILE_NAME}) {
        if (!storage.IsNodeDownloaded(id)) {
            storage.DownloadNode(id);
        }
    }
    // The engine looks for newer maps only when a download starts; CoMaps'
    // own apps ask as they open, and so does this one, so the maps on the
    // phone are offered as updates when OpenStreetMap's data moves on.
    storage.SetCheckUpdatesListener([this](storage::CheckUpdatesStatus const &) { emit regionsChanged(); });
    checkForUpdates(12 * 3600);
    updateSuggestedRegion();
}

// The world maps come from the map list the bundle ships with, and the
// mirror only keeps recent versions, so on a first start their download can
// fail (404). The newer list fetched meanwhile is held back by CoMaps until
// that download ends; the first retry's end lets it in, and the next retry
// asks for the version the mirror has. Without this the map stayed black.
void Maps::retryWorldIfFailed(const std::string &id)
{
    if (id != WORLD_FILE_NAME && id != WORLD_COASTS_FILE_NAME) {
        return;
    }
    storage::NodeAttrs a;
    framework().GetStorage().GetNodeAttrs(id, a);
    if (a.m_status != storage::NodeStatus::Error || m_worldRetries >= 6) {
        return;
    }
    ++m_worldRetries;
    QTimer::singleShot(2000, this, [this, id] {
        if (g_framework) {
            framework().GetStorage().RetryDownloadNode(id);
        }
    });
}

void Maps::checkForUpdates(int notWithinSeconds)
{
    if (!m_engineRunning) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_lastUpdateCheck > 0 && now - m_lastUpdateCheck < notWithinSeconds) {
        return;
    }
    m_lastUpdateCheck = now;
    framework().GetStorage().RunCountriesCheckAsyncSaveOnly();
}

void Maps::search(const QString &query)
{
    const QString q = query.trimmed();
    m_searchedFor = q;
    if (q.isEmpty()) {
        cancelSearch();
        return;
    }
    const quint64 stamp = ++m_searchStamp;
    search::EverywhereSearchParams params{
        q.toStdString(), languages::GetCurrentNorm(), {}, false,
        [this, stamp](search::Results results, std::vector<search::ProductInfo>) {
            if (stamp != m_searchStamp) {
                return;
            }
            m_rawResults.clear();
            m_results.clear();
            const auto pos = framework().GetCurrentPosition();
            for (auto const &r : results) {
                if (r.IsSuggest() || !r.HasPoint()) {
                    continue;
                }
                QVariantMap item;
                item["title"] = qs(r.GetString());
                QString kind = r.GetResultType() == search::Result::Type::Feature ? qs(r.GetLocalizedFeatureType())
                                                                                   : QString();
                item["kind"] = kind;
                item["address"] = qs(r.GetAddress());
                if (pos) {
                    item["distance"] = distanceText(
                        platform::Distance::CreateFormatted(mercator::DistanceOnEarth(*pos, r.GetFeatureCenter())));
                }
                item["index"] = int(m_rawResults.size());
                m_results << item;
                m_rawResults.push_back(r);
                if (m_rawResults.size() >= 40) {
                    break;
                }
            }
            m_searching = !results.IsEndMarker();
            emit resultsChanged();
        }};
    m_searching = framework().GetSearchAPI().SearchEverywhere(std::move(params));
    emit resultsChanged();
}

void Maps::cancelSearch()
{
    ++m_searchStamp;
    framework().GetSearchAPI().CancelAllSearches();
    m_searching = false;
    m_rawResults.clear();
    m_results.clear();
    emit resultsChanged();
}

void Maps::showResult(int index)
{
    if (index < 0 || size_t(index) >= m_rawResults.size()) {
        return;
    }
    framework().ShowSearchResult(m_rawResults[size_t(index)]);
}

void Maps::updatePlace()
{
    Framework &fw = framework();
    if (!fw.HasPlacePageInfo()) {
        m_placeOpen = false;
        emit placeChanged();
        return;
    }
    place_page::Info const &info = fw.GetCurrentPlacePageInfo();
    QVariantMap p;
    QString title = qs(info.GetTitle());
    if (info.IsMyPosition()) {
        title = tr("You are here");
    }
    p["title"] = title.isEmpty() ? qs(info.GetSubtitle()) : title;
    p["kind"] = title.isEmpty() ? QString() : qs(info.GetSubtitle());
    QString address = qs(info.GetSecondarySubtitle());
    if (address.isEmpty() || address == p["title"].toString()) {
        address = qs(fw.GetAddressAtPoint(info.GetMercator()).FormatAddress());
    }
    p["address"] = address;
    const auto ll = info.GetLatLon();
    p["latitude"] = ll.m_lat;
    p["longitude"] = ll.m_lon;
    p["coordinates"] = QString("%1, %2").arg(ll.m_lat, 0, 'f', 5).arg(ll.m_lon, 0, 'f', 5);
    const std::string_view hours = info.GetOpeningHours();
    p["hours"] = qs(hours).split(';', Qt::SkipEmptyParts).replaceInStrings(QRegularExpression("^\\s+"), "");
    p["hoursNow"] = hoursNow(hours);
    p["phone"] = qs(info.GetMetadata(feature::Metadata::FMD_PHONE_NUMBER)).section(';', 0, 0).trimmed();
    QString web = qs(info.GetMetadata(feature::Metadata::FMD_WEBSITE));
    p["website"] = web;
    p["websiteLabel"] = QUrl(web.startsWith("http") ? web : "https://" + web).host().remove(QRegularExpression("^www\\."));
    p["saved"] = info.IsBookmark();
    p["savedId"] = info.IsBookmark() ? QString::number(info.GetBookmarkId()) : QString();
    p["isMyPosition"] = info.IsMyPosition();
    if (const auto pos = fw.GetCurrentPosition(); pos && !info.IsMyPosition()) {
        p["distance"] = distanceText(
            platform::Distance::CreateFormatted(mercator::DistanceOnEarth(*pos, info.GetMercator())));
    }
    m_place = p;
    m_placeOpen = true;
    emit placeChanged();
}

void Maps::closePlace()
{
    framework().DeactivateMapSelection();
    m_placeOpen = false;
    emit placeChanged();
}

void Maps::copyPlace()
{
    const double lat = m_place.value("latitude").toDouble();
    const double lon = m_place.value("longitude").toDouble();
    QStringList lines{m_place.value("title").toString()};
    if (!m_place.value("address").toString().isEmpty()) {
        lines << m_place.value("address").toString();
    }
    lines << QString("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=18/%1/%2")
                 .arg(lat, 0, 'f', 6)
                 .arg(lon, 0, 'f', 6);
    QGuiApplication::clipboard()->setText(lines.join('\n'));
    emit notice(tr("Copied"));
}

void Maps::copyCoordinates()
{
    QGuiApplication::clipboard()->setText(m_place.value("coordinates").toString());
    emit notice(tr("Copied"));
}

void Maps::openExternally(const QString &uri)
{
    openOutside(uri);
}

void Maps::routeTo(const QString &mode)
{
    m_destLat = m_place.value("latitude").toDouble();
    m_destLon = m_place.value("longitude").toDouble();
    m_destName = m_place.value("title").toString();
    setRouteMode(mode);
}

void Maps::setRouteMode(const QString &mode)
{
    m_routeMode = mode;
    auto &rm = framework().GetRoutingManager();
    rm.CloseRouting(true);
    rm.SetRouter(routerFor(mode));
    if (!m_hasPosition) {
        m_routeState = "failed";
        m_routeError = tr("Your location is needed for directions.");
        emit routeChanged();
        return;
    }
    RouteMarkData start;
    start.m_pointType = RouteMarkType::Start;
    start.m_isMyPosition = true;
    rm.AddRoutePoint(std::move(start));
    RouteMarkData finish;
    finish.m_pointType = RouteMarkType::Finish;
    finish.m_position = mercator::FromLatLon(m_destLat, m_destLon);
    finish.m_title = m_destName.toStdString();
    rm.AddRoutePoint(std::move(finish));
    m_routeState = "building";
    m_routeError.clear();
    m_routeSummary.clear();
    emit routeChanged();
    rm.BuildRoute();
}

void Maps::onRouteBuilt(int code)
{
    const auto rc = routing::RouterResultCode(code);
    if (rc == routing::RouterResultCode::Cancelled) {
        return;
    }
    auto &rm = framework().GetRoutingManager();
    if (rc != routing::RouterResultCode::NoError && rc != routing::RouterResultCode::HasWarnings) {
        if (m_navigating) {
            return; // a failed reroute: keep guiding along the old one
        }
        m_routeState = "failed";
        m_routeError = routeErrorText(rc);
        emit routeChanged();
        return;
    }
    routing::FollowingInfo info;
    rm.GetRouteFollowingInfo(info);
    m_routeSummary = {{"distance", distanceText(info.m_distToTarget)},
                      {"duration", durationText(info.m_time)},
                      {"arrival", arrivalText(info.m_time)},
                      {"destination", m_destName}};
    m_routeState = "ready";
    emit routeChanged();
    if (!m_navigating) {
        // After the route card has grown to its final height, so the route
        // is framed in the part of the map that stays visible.
        QTimer::singleShot(150, this, &Maps::showWholeRoute);
    }
}

void Maps::showWholeRoute()
{
    Framework &fw = framework();
    m2::RectD rect;
    rect.Add(mercator::FromLatLon(m_destLat, m_destLon));
    if (const auto pos = fw.GetCurrentPosition()) {
        rect.Add(*pos);
    }
    if (auto const &poly = fw.GetRoutingManager().GetRoutePolyline(); poly.IsValid()) {
        for (auto const &pt : poly.GetPolyline().GetPoints()) {
            rect.Add(pt);
        }
    }
    rect.Scale(1.15);
    // Street level at most, so a short walk is not shown as one building.
    fw.ShowRect(rect, 17, true, true);
}

void Maps::startNavigation()
{
    auto &rm = framework().GetRoutingManager();
    if (m_routeState != u"ready") {
        return;
    }
    rm.EnableTurnNotifications(m_voice && m_speech->available());
    rm.FollowRoute();
    framework().SwitchToUsingVehicleStyle(m_routeMode == u"car");
    setNavigating(true);
    m_dev->follow(rm.GetRoutePolyline().GetPolyline().GetPoints(), m_routeMode);
    updateGuidance();
}

void Maps::endRoute()
{
    auto &rm = framework().GetRoutingManager();
    rm.CloseRouting(true);
    framework().SwitchToUsingVehicleStyle(false);
    m_dev->stopFollowing();
    setNavigating(false);
    m_routeState = "idle";
    m_routeSummary.clear();
    m_guidance.clear();
    emit routeChanged();
    emit guidanceChanged();
}

void Maps::setNavigating(bool on)
{
    if (m_navigating == on) {
        return;
    }
    m_navigating = on;
    inhibitIdle(on);
    emit routeChanged();
    emit wantsPositionChanged(on);
}

// Keeps the screen on while guiding, through the portal (the app cannot
// reach the shell directly from its sandbox). Closing the request ends it.
void Maps::inhibitIdle(bool on)
{
    auto bus = QDBusConnection::sessionBus();
    if (on && m_inhibitHandle.isEmpty()) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
                                                        "/org/freedesktop/portal/desktop",
                                                        "org.freedesktop.portal.Inhibit", "Inhibit");
        // 8 is "idle": stop the screen from blanking and the phone from sleeping.
        m << QString() << uint(8) << QVariantMap{{"reason", tr("Giving directions")}};
        const QDBusReply<QDBusObjectPath> reply = bus.call(m, QDBus::Block, 2000);
        if (reply.isValid()) {
            m_inhibitHandle = reply.value().path();
        } else {
            qWarning("wild-maps: could not keep the screen on: %s", qPrintable(reply.error().message()));
        }
    } else if (!on && !m_inhibitHandle.isEmpty()) {
        bus.asyncCall(QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", m_inhibitHandle,
                                                     "org.freedesktop.portal.Request", "Close"));
        m_inhibitHandle.clear();
    }
}

void Maps::updateGuidance()
{
    if (!m_navigating) {
        return;
    }
    auto &rm = framework().GetRoutingManager();
    if (!rm.IsRoutingActive()) {
        return;
    }
    routing::FollowingInfo info;
    rm.GetRouteFollowingInfo(info);
    if (!info.IsValid()) {
        return;
    }
    const bool walking = m_routeMode == u"walk";
    const QString turn = walking ? turnKey(info.m_pedestrianTurn) : turnKey(info.m_turn);
    QVariantMap g;
    g["turn"] = turn;
    g["turnText"] = turnText(turn);
    g["exit"] = int(info.m_exitNum);
    g["toTurn"] = distanceText(info.m_distToTurn);
    g["street"] = qs(info.m_nextStreetName);
    g["remaining"] = distanceText(info.m_distToTarget);
    g["duration"] = durationText(info.m_time);
    g["arrival"] = arrivalText(info.m_time);
    g["progress"] = info.m_completionPercent / 100.0;
    g["finished"] = rm.IsRouteFinished();
    m_guidance = g;
    emit guidanceChanged();

    if (m_voice && m_speech->available()) {
        std::vector<std::string> words;
        rm.GenerateNotifications(words, true);
        for (auto const &w : words) {
            m_speech->say(qs(w));
        }
    }
}

bool Maps::simulatedLocation() const
{
    return m_dev->enabled();
}

void Maps::setPosition(double latitude, double longitude, double accuracy)
{
    if (m_dev->enabled()) {
        return; // the simulated position wins, so the two never fight
    }
    location::GpsInfo info;
    info.m_source = location::EAndroidNative;
    info.m_latitude = latitude;
    info.m_longitude = longitude;
    info.m_horizontalAccuracy = accuracy > 0 ? accuracy : 50;
    info.m_timestamp = QDateTime::currentMSecsSinceEpoch() / 1000.0;
    framework().OnLocationUpdate(info);
    if (!m_hasPosition) {
        m_hasPosition = true;
        emit positionChanged();
    }
    updateGuidance();
}

void Maps::positionUnavailable()
{
    if (!m_hasPosition) {
        framework().OnLocationError(location::EDenied);
    }
}

void Maps::nextPositionMode()
{
    Framework &fw = framework();
    // From the whole world, "where am I" means the streets around you, not
    // the same continent with a dot on it.
    if (const auto pos = fw.GetCurrentPosition(); pos && fw.GetDrawScale() < 12) {
        fw.SetViewportCenter(*pos, 16, true);
        return;
    }
    fw.SwitchMyPositionNextMode();
}

void Maps::startSimulatedLocation()
{
    m_dev->start();
}

void Maps::reloadSaved()
{
    auto &bm = framework().GetBookmarkManager();
    QVariantList list;
    for (auto group : bm.GetUnsortedBmGroupsIdList()) {
        for (auto id : bm.GetUserMarkIds(group)) {
            Bookmark const *b = bm.GetBookmark(id);
            if (!b) {
                continue;
            }
            const auto ll = mercator::ToLatLon(b->GetPivot());
            QVariantMap item{{"id", QString::number(id)},
                             {"title", qs(b->GetPreferredName())},
                             {"address", qs(framework().GetAddressAtPoint(b->GetPivot()).FormatAddress())},
                             {"latitude", ll.m_lat},
                             {"longitude", ll.m_lon}};
            if (const auto pos = framework().GetCurrentPosition()) {
                item["distance"] = distanceText(
                    platform::Distance::CreateFormatted(mercator::DistanceOnEarth(*pos, b->GetPivot())));
            }
            list << item;
        }
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("title").toString().localeAwareCompare(b.toMap().value("title").toString()) < 0;
    });
    m_saved = list;
    emit savedChanged();
}

void Maps::togglePlaceSaved()
{
    Framework &fw = framework();
    auto &bm = fw.GetBookmarkManager();
    if (!fw.HasPlacePageInfo()) {
        return;
    }
    place_page::Info const &info = fw.GetCurrentPlacePageInfo();
    if (info.IsBookmark()) {
        bm.GetEditSession().DeleteBookmark(info.GetBookmarkId());
        emit notice(tr("Removed from saved places"));
    } else {
        kml::BookmarkData data;
        data.m_name = info.FormatNewBookmarkName();
        data.m_point = info.GetMercator();
        for (uint32_t t : info.GetTypes()) {
            data.m_featureTypes.push_back(classif().GetIndexForType(t));
        }
        bm.GetEditSession().CreateBookmark(std::move(data), bm.LastEditedBMCategory());
        emit notice(tr("Saved"));
    }
    reloadSaved();
    // Rebuild the card from the point, so it now knows its bookmark.
    place_page::BuildInfo build;
    build.m_mercator = info.GetMercator();
    build.m_featureId = info.GetID();
    build.m_needAnimationOnSelection = false;
    fw.BuildAndSetPlacePageInfo(build);
}

void Maps::showSaved(const QString &id)
{
    framework().ShowBookmark(kml::MarkId(id.toULongLong()));
}

void Maps::removeSaved(const QString &id)
{
    framework().GetBookmarkManager().GetEditSession().DeleteBookmark(kml::MarkId(id.toULongLong()));
    reloadSaved();
}

QVariantMap Maps::regionMap(const std::string &id) const
{
    auto const &storage = framework().GetStorage();
    storage::NodeAttrs a;
    storage.GetNodeAttrs(id, a);
    QString state;
    switch (a.m_status) {
    case storage::NodeStatus::Downloading:
    case storage::NodeStatus::Applying: state = "downloading"; break;
    case storage::NodeStatus::InQueue: state = "queued"; break;
    case storage::NodeStatus::Error: state = "failed"; break;
    case storage::NodeStatus::OnDiskOutOfDate: state = "update"; break;
    case storage::NodeStatus::OnDisk: state = "ready"; break;
    case storage::NodeStatus::Partly: state = "partly"; break;
    default: state = "absent"; break;
    }
    const qint64 size = qint64(a.m_mwmSize);
    double progress = 0;
    if (a.m_downloadingProgress.m_bytesTotal > 0) {
        progress = double(a.m_downloadingProgress.m_bytesDownloaded) / double(a.m_downloadingProgress.m_bytesTotal);
    }
    // Some region names join their parts with a long dash; Wild OS
    // copy uses commas.
    static const QRegularExpression dash(QStringLiteral("\\s*[\\x{2013}\\x{2014}]\\s*"));
    QString name = qs(a.m_nodeLocalName).replace(dash, QStringLiteral(", "));
    if (name.isEmpty()) {
        name = qs(id);
    }
    return {{"id", qs(id)},
            {"name", name},
            {"group", a.m_mwmCounter > 1},
            {"size", size},
            {"sizeText", formatBytes(size)},
            {"localSize", qint64(a.m_localMwmSize)},
            {"localSizeText", formatBytes(qint64(a.m_localMwmSize))},
            {"count", int(a.m_mwmCounter)},
            {"localCount", int(a.m_localMwmCounter)},
            {"state", state},
            {"progress", progress}};
}

QVariantList Maps::regions(const QString &parent) const
{
    auto const &storage = framework().GetStorage();
    storage::CountriesVec children;
    storage.GetChildren(parent.isEmpty() ? storage.GetRootId() : parent.toStdString(), children);
    QVariantList out;
    for (auto const &c : children) {
        if (c == WORLD_FILE_NAME || c == WORLD_COASTS_FILE_NAME) {
            continue;
        }
        out << regionMap(c);
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("name").toString().localeAwareCompare(b.toMap().value("name").toString()) < 0;
    });
    return out;
}

QVariantMap Maps::region(const QString &id) const
{
    return regionMap(id.toStdString());
}

QVariantList Maps::downloadedRegions() const
{
    auto const &storage = framework().GetStorage();
    QVariantList out;
    storage.ForEachInSubtree(storage.GetRootId(), [&](storage::CountryId const &id, bool group) {
        if (group) {
            return;
        }
        QVariantMap r = regionMap(id);
        if (r.value("state").toString() != u"absent") {
            if (id == WORLD_FILE_NAME) {
                r["name"] = tr("World overview");
            } else if (id == WORLD_COASTS_FILE_NAME) {
                r["name"] = tr("World coastlines");
            }
            r["world"] = id == WORLD_FILE_NAME || id == WORLD_COASTS_FILE_NAME;
            out << r;
        }
    });
    return out;
}

void Maps::download(const QString &id)
{
    framework().GetStorage().DownloadNode(id.toStdString());
}

void Maps::removeRegion(const QString &id)
{
    framework().GetStorage().DeleteNode(id.toStdString());
}

void Maps::cancelDownload(const QString &id)
{
    framework().GetStorage().CancelDownloadNode(id.toStdString());
}

qint64 Maps::downloadedBytes() const
{
    auto const &storage = framework().GetStorage();
    storage::NodeAttrs a;
    storage.GetNodeAttrs(storage.GetRootId(), a);
    return qint64(a.m_localMwmSize);
}

QString Maps::mapServer() const
{
    return QUrl(QString::fromLatin1(kMapServer)).host();
}

QString Maps::dataVersion() const
{
    const QString v = QString::number(framework().GetStorage().GetCurrentDataVersion());
    // Versions are YYMMDD.
    const QDate d = QDate::fromString("20" + v, "yyyyMMdd");
    return d.isValid() ? QLocale().toString(d, "d MMMM yyyy") : v;
}

// Offers the region under the middle of the map when it is not on the
// phone yet, the way the map says what it needs to be useful offline.
void Maps::updateSuggestedRegion()
{
    Framework &fw = framework();
    if (fw.GetDrawScale() < 6) {
        if (!m_suggestedRegion.isEmpty()) {
            m_suggestedRegion.clear();
            emit regionsChanged();
        }
        return;
    }
    const std::string id = fw.GetCountryInfoGetter().GetRegionCountryId(fw.GetViewportCenter());
    QVariantMap r;
    if (!id.empty()) {
        r = regionMap(id);
        if (r.value("state").toString() == u"ready") {
            r.clear();
        }
    }
    if (r != m_suggestedRegion) {
        m_suggestedRegion = r;
        emit regionsChanged();
    }
}

void Maps::setVoice(bool on)
{
    if (m_voice == on) {
        return;
    }
    m_voice = on;
    framework().GetRoutingManager().EnableTurnNotifications(on && m_speech->available());
    if (!on) {
        m_speech->stop();
    }
    emit voiceChanged();
}

bool Maps::voiceAvailable() const
{
    return m_speech->available();
}

QString Maps::formatBytes(qint64 bytes) const
{
    if (bytes < 1000 * 1000) {
        return tr("%1 KB").arg(qMax<qint64>(1, bytes / 1000));
    }
    if (bytes < 1000LL * 1000 * 1000) {
        return tr("%1 MB").arg(qRound(bytes / 1e6));
    }
    return tr("%1 GB").arg(QLocale().toString(bytes / 1e9, 'f', 1));
}
