#include "perfstate.h"

#include <QDir>
#include <QGuiApplication>
#include <QSaveFile>
#include <QStandardPaths>
#include <QWindow>

#include "apps.h"
#include "calls.h"
#include "media.h"
#include "power.h"
#include "screensaver.h"
#include "toplevels.h"

PerfState::PerfState(QObject *parent)
    : QObject(parent)
{
    // Changes that come together (unlock, then the app coming back) make
    // one write.
    m_write.setSingleShot(true);
    m_write.setInterval(0);
    connect(&m_write, &QTimer::timeout, this, &PerfState::write);
    m_write.start();
    m_openingTimeout.setSingleShot(true);
    m_openingTimeout.setInterval(3000);
    connect(&m_openingTimeout, &QTimer::timeout, this, [this] {
        m_opening.clear();
        update();
    });
}

void PerfState::setRecentsShowing(bool on)
{
    if (on != m_recents) {
        m_recents = on;
        update();
    }
}

void PerfState::opening(const QString &appId)
{
    m_opening = m_apps ? m_apps->desktopIdForWindow(appId) : appId;
    m_openingTimeout.start();
    update();
}

void PerfState::setActiveApp(const QString &desktopId)
{
    m_active = desktopId;
    update();
}

void PerfState::setLocked(bool locked)
{
    m_locked = locked;
    update();
}

void PerfState::setHomeShown(bool shown)
{
    if (!shown) {
        m_opening.clear();
    }
    m_home = shown;
    update();
}

void PerfState::setScreenOn(bool on)
{
    m_screenOn = on;
    update();
}

void PerfState::setKeep(const QStringList &ids)
{
    QStringList sorted = ids;
    sorted.removeAll(QString());
    sorted.removeDuplicates();
    sorted.sort();
    if (sorted != m_keep) {
        m_keep = sorted;
        update();
    }
}

void PerfState::watchWindows()
{
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        if (w->title() == QLatin1String("wild-shell home") && w != m_homeWindow) {
            m_homeWindow = w;
            connect(w, &QWindow::visibleChanged, this, [this](bool visible) { setHomeShown(visible); });
            setHomeShown(w->isVisible());
        }
    }
}

void PerfState::update()
{
    QString fg = m_locked || m_home || m_recents ? QString() : m_active;
    if (!m_locked && !m_opening.isEmpty()) {
        fg = m_opening;
    }
    if (fg != m_foreground) {
        m_foreground = fg;
        emit changed();
    }
    m_write.start();
}

void PerfState::write()
{
    const QString text = QStringLiteral("foreground=%1\nscreen=%2\nkeep=%3\n")
                             .arg(m_foreground, m_screenOn ? "on" : "off", m_keep.join(' '));
    if (text == m_written) {
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
    QDir().mkpath(dir);
    QSaveFile f(dir + "/perf-state");
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
        qWarning("could not write %s/perf-state", qPrintable(dir));
        return;
    }
    m_written = text;
    emit changed();
}

void PerfState::follow(AppModel *apps, ToplevelModel *windows, ScreenSaver *screensaver, Power *power,
                       Media *media, Calls *calls)
{
    m_apps = apps;
    connect(apps, &AppModel::launched, this, &PerfState::opening);
    auto active = [=, this] { setActiveApp(apps->desktopIdForWindow(windows->activeAppId())); };
    connect(windows, &ToplevelModel::activeChanged, this, active);
    connect(apps, &AppModel::countChanged, this, active);
    active();

    connect(screensaver, &ScreenSaver::lockedChanged, this, [=, this] { setLocked(screensaver->locked()); });
    setLocked(screensaver->locked());
    connect(power, &Power::screenOnChanged, this, [=, this] { setScreenOn(power->screenOn()); });
    setScreenOn(power->screenOn());

    auto keep = [=, this] {
        QStringList ids;
        if (media->playing()) {
            // MPRIS names the player's desktop entry; failing that, its bus
            // name usually ends in the app id.
            ids << apps->desktopIdForWindow(media->desktopEntry());
        }
        if (calls->active()) {
            // The phone app is what holds the call's audio and screen.
            for (const QString &phone : {QStringLiteral("org.wildos.Phone"), QStringLiteral("org.gnome.Calls")}) {
                if (apps->ids().contains(phone)) {
                    ids << phone;
                    break;
                }
            }
        }
        // Apps holding the screen on or the phone awake (navigation, a
        // video): they keep going while another app is in front.
        for (const QString &id : power->inhibitingApps()) {
            ids << apps->desktopIdForWindow(id);
        }
        setKeep(ids);
    };
    connect(power, &Power::inhibitingAppsChanged, this, keep);
    connect(media, &Media::changed, this, keep);
    connect(calls, &Calls::changed, this, keep);
    connect(apps, &AppModel::countChanged, this, keep);
    keep();
}
