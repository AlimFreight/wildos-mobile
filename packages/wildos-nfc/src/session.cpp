#include "session.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/rfkill.h>
#include <unistd.h>

namespace {
const QString SCREENSAVER = QStringLiteral("org.gnome.ScreenSaver");
const QString SCREENSAVER_PATH = QStringLiteral("/org/gnome/ScreenSaver");
}

Session::Session(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(SCREENSAVER, SCREENSAVER_PATH, SCREENSAVER, QStringLiteral("ActiveChanged"), this,
                SLOT(onLockChanged(bool)));
    // A restarted shell starts locked; ask again whenever it comes back.
    auto *watcher = new QDBusServiceWatcher(SCREENSAVER, bus,
                                            QDBusServiceWatcher::WatchForRegistration
                                                | QDBusServiceWatcher::WatchForUnregistration,
                                            this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &Session::queryLock);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this,
            [this] { update(false, m_screenOn, m_nfcAllowed); });
    queryLock();

    // The shell replaces perf-state with a rename (QSaveFile), so the
    // folder is watched, not the file.
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty()) {
        m_stateDir = runtime + QStringLiteral("/wildos");
        m_watcher = new QFileSystemWatcher(this);
        m_watcher->addPath(runtime);
        if (QDir(m_stateDir).exists()) {
            m_watcher->addPath(m_stateDir);
        }
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &Session::readScreen);
    }
    readScreen();

    openRfkill();
}

Session::~Session()
{
    if (m_rfkillFd >= 0) {
        close(m_rfkillFd);
    }
}

void Session::queryLock()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SCREENSAVER, SCREENSAVER_PATH, SCREENSAVER,
                                                      QStringLiteral("GetActive"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 3000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<bool> reply = *w;
        // No answer is treated as locked: a tag is never acted on unless
        // the shell has said the phone is open.
        update(reply.isValid() && !reply.value(), m_screenOn, m_nfcAllowed);
        w->deleteLater();
    });
}

void Session::onLockChanged(bool locked)
{
    update(!locked, m_screenOn, m_nfcAllowed);
}

void Session::readScreen()
{
    if (m_watcher && !m_stateDir.isEmpty() && !m_watcher->directories().contains(m_stateDir)
        && QDir(m_stateDir).exists()) {
        m_watcher->addPath(m_stateDir);
    }
    bool on = true;
    QFile f(m_stateDir + QStringLiteral("/perf-state"));
    if (!m_stateDir.isEmpty() && f.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = f.readAll().split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith("screen=")) {
                on = line.mid(7).trimmed() != "off";
            }
        }
    }
    update(m_unlocked, on, m_nfcAllowed);
}

void Session::openRfkill()
{
    // logind gives the active session /dev/rfkill (Settings' NFC switch
    // writes it), and opening it lists every switch as an ADD event.
    m_rfkillFd = open("/dev/rfkill", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_rfkillFd < 0) {
        qWarning("wildos-nfc: /dev/rfkill: %s; reading the switch from sysfs once", strerror(errno));
        rescanRfkill();
        return;
    }
    m_rfkillNotifier = new QSocketNotifier(m_rfkillFd, QSocketNotifier::Read, this);
    connect(m_rfkillNotifier, &QSocketNotifier::activated, this, &Session::readRfkill);
    readRfkill();
}

void Session::rescanRfkill()
{
    m_nfcBlocked.clear();
    const QDir dir(QStringLiteral("/sys/class/rfkill"));
    for (const QString &name : dir.entryList({QStringLiteral("rfkill*")}, QDir::Dirs | QDir::System)) {
        QFile type(dir.filePath(name + QStringLiteral("/type")));
        if (!type.open(QIODevice::ReadOnly) || type.readAll().trimmed() != "nfc") {
            continue;
        }
        QFile soft(dir.filePath(name + QStringLiteral("/soft")));
        QFile hard(dir.filePath(name + QStringLiteral("/hard")));
        const bool blocked = (soft.open(QIODevice::ReadOnly) && soft.readAll().trimmed() == "1")
            || (hard.open(QIODevice::ReadOnly) && hard.readAll().trimmed() == "1");
        m_nfcBlocked.insert(name.mid(6).toUInt(), blocked);
    }
    bool allowed = true;
    for (bool b : std::as_const(m_nfcBlocked)) {
        allowed = allowed && !b;
    }
    update(m_unlocked, m_screenOn, allowed);
}

void Session::readRfkill()
{
    for (;;) {
        // Newer kernels send a longer event; the first eight bytes are the
        // same in every version.
        unsigned char buf[64];
        const ssize_t n = read(m_rfkillFd, buf, sizeof buf);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (n < ssize_t(RFKILL_EVENT_SIZE_V1)) {
            break;
        }
        rfkill_event ev;
        memcpy(&ev, buf, RFKILL_EVENT_SIZE_V1);
        if (ev.type != RFKILL_TYPE_NFC) {
            continue;
        }
        if (ev.op == RFKILL_OP_DEL) {
            m_nfcBlocked.remove(ev.idx);
        } else if (ev.op == RFKILL_OP_ADD || ev.op == RFKILL_OP_CHANGE) {
            m_nfcBlocked.insert(ev.idx, ev.soft || ev.hard);
        }
    }
    bool allowed = true;
    for (bool b : std::as_const(m_nfcBlocked)) {
        allowed = allowed && !b;
    }
    update(m_unlocked, m_screenOn, allowed);
}

void Session::update(bool unlocked, bool screenOn, bool nfcAllowed)
{
    if (unlocked == m_unlocked && screenOn == m_screenOn && nfcAllowed == m_nfcAllowed) {
        return;
    }
    m_unlocked = unlocked;
    m_screenOn = screenOn;
    m_nfcAllowed = nfcAllowed;
    qInfo("wildos-nfc: %s, screen %s, NFC switch %s", unlocked ? "unlocked" : "locked", screenOn ? "on" : "off",
          nfcAllowed ? "on" : "off");
    emit changed();
}
