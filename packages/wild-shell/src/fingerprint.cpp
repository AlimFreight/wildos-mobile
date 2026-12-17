#include "fingerprint.h"

#include "keyboardstate.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QProcess>
#include <QScreen>
#include <QTouchEvent>
#include <QWindow>

#include <functional>
#include <pwd.h>
#include <unistd.h>

static const QString Service = QStringLiteral("net.reactivated.Fprint");
static const QString ManagerPath = QStringLiteral("/net/reactivated/Fprint/Manager");
static const QString ManagerIface = QStringLiteral("net.reactivated.Fprint.Manager");
static const QString DeviceIface = QStringLiteral("net.reactivated.Fprint.Device");
static const QString UiDir = QStringLiteral("/run/wildos-fp-ui");
static const QString ResetHelper = QStringLiteral("/usr/lib/wildos-fp/wildos-fp-resetlockout");

// After the capture ends or the finger lifts (README, "The unlocking touch").
static constexpr int AfterReleaseMs = 500;
// The bridge counts an inhibit file for 15 s; refreshed well inside that.
static constexpr int InhibitRefreshMs = 5000;
// The circle the guard keeps clear, a little wider than the sensor so a
// finger that lands on its rim is still the sensor's.
static constexpr qreal GuardMargin = 1.15;

namespace {

void call(QObject *ctx, const QString &path, const QString &iface, const QString &method,
          const QVariantList &args, std::function<void(const QDBusMessage &)> done)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(Service, path, iface, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 10000), ctx);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

bool isError(const QDBusMessage &m) { return m.type() != QDBusMessage::ReplyMessage; }

} // namespace

Fingerprint::Fingerprint(KeyboardState *keyboard, QObject *parent)
    : QObject(parent)
    , m_keyboard(keyboard)
{
    if (const passwd *pw = getpwuid(getuid())) {
        m_user = QString::fromLocal8Bit(pw->pw_name);
    }
    m_reread.setSingleShot(true);
    m_reread.setInterval(30);
    connect(&m_reread, &QTimer::timeout, this, &Fingerprint::readState);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reread, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reread, qOverload<>(&QTimer::start));

    m_inhibitTimer.setInterval(InhibitRefreshMs);
    connect(&m_inhibitTimer, &QTimer::timeout, this, &Fingerprint::updateInhibit);
    if (m_keyboard) {
        connect(m_keyboard, &KeyboardState::changed, this, &Fingerprint::updateInhibit);
    }
    connect(this, &Fingerprint::sensorChanged, this, &Fingerprint::updateInhibit);

    // fprintd is started on demand by D-Bus and leaves again when idle; a
    // fresh start (or the emulator's stand-in) is a reason to look again.
    auto *names = new QDBusServiceWatcher(Service, QDBusConnection::systemBus(),
                                          QDBusServiceWatcher::WatchForRegistration, this);
    connect(names, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        if (!m_available) {
            refresh();
        }
    });

    qApp->installEventFilter(this);
    refresh();
}

void Fingerprint::refresh()
{
    watchState();
    call(this, ManagerPath, ManagerIface, "GetDevices", {}, [this](const QDBusMessage &reply) {
        QString device;
        if (!isError(reply) && !reply.arguments().isEmpty()) {
            const auto paths = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().first());
            if (!paths.isEmpty()) {
                device = paths.first().path();
            }
        }
        if (device != m_device) {
            auto bus = QDBusConnection::systemBus();
            if (!m_device.isEmpty()) {
                bus.disconnect(Service, m_device, DeviceIface, "VerifyStatus", this,
                               SLOT(onVerifyStatus(QString,bool)));
            }
            m_device = device;
            if (!m_device.isEmpty()) {
                bus.connect(Service, m_device, DeviceIface, "VerifyStatus", this,
                            SLOT(onVerifyStatus(QString,bool)));
            }
        }
        const bool was = available();
        m_available = !m_device.isEmpty();
        if (was != available()) {
            emit availableChanged();
        }
        if (m_available) {
            listEnrolled();
        } else if (m_enrolled != 0) {
            m_enrolled = 0;
            emit enrolledChanged();
        }
    });
}

void Fingerprint::listEnrolled()
{
    call(this, m_device, DeviceIface, "ListEnrolledFingers", {m_user}, [this](const QDBusMessage &reply) {
        // NoEnrolledPrints is an error, not an empty list.
        int n = 0;
        if (!isError(reply) && !reply.arguments().isEmpty()) {
            n = reply.arguments().first().toStringList().size();
        }
        if (n != m_enrolled) {
            m_enrolled = n;
            emit enrolledChanged();
        }
        if (m_want && m_phase == Idle) {
            start();
        }
    });
}

void Fingerprint::setPhase(Phase phase)
{
    const bool was = verifying();
    m_phase = phase;
    if (was != verifying()) {
        emit verifyingChanged();
    }
}

void Fingerprint::start()
{
    m_want = true;
    if (!available() || m_enrolled == 0 || m_phase != Idle) {
        return;
    }
    claim();
}

void Fingerprint::stop()
{
    m_want = false;
    if (m_phase == Verifying) {
        verifyStop(true);
    }
    // Claiming, Starting and Stopping see m_want in their replies.
}

void Fingerprint::claim()
{
    setPhase(Claiming);
    // "": the caller's own prints.
    call(this, m_device, DeviceIface, "Claim", {QString()}, [this](const QDBusMessage &reply) {
        if (isError(reply)) {
            // In use (Settings is enrolling) or the bridge is not there; the
            // next lock tries again.
            qInfo("fingerprint: claim refused: %s", qPrintable(reply.errorName()));
            setPhase(Idle);
            m_want = false;
            emit failed();
            settle();
            return;
        }
        if (m_want) {
            verifyStart();
        } else {
            release();
        }
    });
}

void Fingerprint::verifyStart()
{
    setPhase(Starting);
    call(this, m_device, DeviceIface, "VerifyStart", {QStringLiteral("any")}, [this](const QDBusMessage &reply) {
        if (isError(reply)) {
            qInfo("fingerprint: verify refused: %s", qPrintable(reply.errorName()));
            if (reply.errorName().endsWith("NoEnrolledPrints") && m_enrolled != 0) {
                m_enrolled = 0;
                emit enrolledChanged();
            }
            m_want = false;
            emit failed();
            release();
            return;
        }
        setPhase(Verifying);
        if (!m_want) {
            verifyStop(true);
        }
    });
}

void Fingerprint::verifyStop(bool thenRelease)
{
    setPhase(Stopping);
    call(this, m_device, DeviceIface, "VerifyStop", {}, [this, thenRelease](const QDBusMessage &) {
        if (thenRelease || !m_want) {
            release();
        } else {
            verifyStart();
        }
    });
}

void Fingerprint::release()
{
    setPhase(Releasing);
    call(this, m_device, DeviceIface, "Release", {}, [this](const QDBusMessage &) {
        setPhase(Idle);
        settle();
    });
}

void Fingerprint::settle()
{
    if (m_phase != Idle) {
        return;
    }
    if (!m_pendingPin.isEmpty()) {
        runReset();
    }
}

void Fingerprint::onVerifyStatus(const QString &result, bool done)
{
    if (m_phase != Verifying && m_phase != Starting) {
        return;
    }
    if (result == QLatin1String("verify-match")) {
        m_want = false;
        emit matched();
        verifyStop(true);
        return;
    }
    if (result == QLatin1String("verify-no-match")) {
        emit noMatch();
    } else if (result == QLatin1String("verify-retry-scan") || result == QLatin1String("verify-swipe-too-short")
               || result == QLatin1String("verify-finger-not-centered")
               || result == QLatin1String("verify-remove-and-retry")) {
        emit retry(result);
    } else {
        // verify-disconnected, verify-unknown-error: the bridge's LOCKOUT
        // arrives as a general error; state.json says which it was.
        readState();
        m_want = false;
        if (m_last == QLatin1String("lockout")) {
            emit lockedOut();
        } else {
            emit failed();
        }
        verifyStop(true);
        return;
    }
    // fprintd ends a verify after each result; the next touch needs a new
    // one, so it is stopped and started again while the lock still wants it.
    if (done) {
        verifyStop(false);
    }
}

void Fingerprint::resetLockout(const QString &pin)
{
    if (!m_available || pin.isEmpty() || !QFileInfo::exists(ResetHelper)) {
        return;
    }
    m_pendingPin = pin;
    settle();
}

void Fingerprint::runReset()
{
    const QByteArray pin = m_pendingPin.toUtf8() + '\n';
    m_pendingPin.clear();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, p, [p](int code) {
        if (code != 0) {
            qInfo("fingerprint: lockout reset failed (%d): %s", code,
                  qPrintable(QString::fromLocal8Bit(p->readAllStandardError()).trimmed()));
        }
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError) { p->deleteLater(); });
    p->start(QStringLiteral("pkexec"), {ResetHelper});
    p->write(pin);
    p->closeWriteChannel();
}

void Fingerprint::watchState()
{
    if (!m_watcher.directories().isEmpty() || !QFileInfo(UiDir).isDir()) {
        if (m_watcher.directories().isEmpty() && m_hasSensor) {
            m_hasSensor = false;
            emit sensorChanged();
        }
        return;
    }
    m_watcher.addPath(UiDir);
    readState();
}

void Fingerprint::readState()
{
    const QString file = UiDir + QStringLiteral("/state.json");
    // The bridge writes the file in place: watch it as well as the folder.
    if (QFileInfo::exists(file) && !m_watcher.files().contains(file)) {
        m_watcher.addPath(file);
    }
    const bool availableBefore = available();
    const bool wasArmed = m_op != QLatin1String("idle") || m_finger || m_contact;
    QFile reason(UiDir + QStringLiteral("/off-reason"));
    const bool refused = reason.open(QIODevice::ReadOnly) && reason.readAll().trimmed() == "data-check";

    QFile f(file);
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly)) {
        o = QJsonDocument::fromJson(f.readAll()).object();
    }
    const bool has = o.contains("x") && o.value("r").toDouble() > 0 && o.value("w").toDouble() > 0;
    const qreal x = o.value("x").toDouble(), y = o.value("y").toDouble(), r = o.value("r").toDouble();
    const qreal w = o.value("w").toDouble(1080), h = o.value("h").toDouble(2400);
    if (has != m_hasSensor || x != m_x || y != m_y || r != m_r || w != m_w || h != m_h) {
        m_hasSensor = has;
        m_x = x, m_y = y, m_r = r, m_w = w, m_h = h;
        emit sensorChanged();
    }

    const QString op = o.value("op").toString(QStringLiteral("idle"));
    const bool finger = o.value("finger").toBool();
    const bool contact = o.value("contact").toBool();
    const QString last = o.value("last").toString();
    const bool drawSpot = o.value("spot").toString() == QLatin1String("draw");
    if (op != m_op || finger != m_finger || contact != m_contact || last != m_last || refused != m_refused
        || drawSpot != m_drawSpot) {
        m_drawSpot = drawSpot;
        m_op = op;
        m_finger = finger;
        m_contact = contact;
        m_last = last;
        m_refused = refused;
        emit stateChanged();
    }
    const bool armed = m_op != QLatin1String("idle") || m_finger || m_contact;
    if (wasArmed && !armed) {
        m_released.start();
    }
    if (availableBefore != available()) {
        emit availableChanged();
    }
}

bool Fingerprint::guarding() const
{
    if (!m_hasSensor) {
        return false;
    }
    if (m_op != QLatin1String("idle") || m_finger || m_contact) {
        return true;
    }
    return m_released.isValid() && m_released.elapsed() < AfterReleaseMs;
}

// Only the shell's full-screen surfaces in portrait sit over the sensor
// the way the panel does, so only there do panel pixels map to the window.
bool Fingerprint::inSensor(QWindow *window, const QPointF &pos) const
{
    const QScreen *screen = window->screen();
    if (!screen || m_w <= 0) {
        return false;
    }
    const QSize s = screen->size();
    if (window->width() < s.width() - 1 || window->height() < s.height() - 1 || window->height() < window->width()) {
        return false;
    }
    const qreal scale = window->width() / m_w;
    const qreal dx = pos.x() - m_x * scale;
    const qreal dy = pos.y() - m_y * scale;
    const qreal r = m_r * scale * GuardMargin;
    return dx * dx + dy * dy <= r * r;
}

bool Fingerprint::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
        break;
    default:
        return false;
    }
    auto *window = qobject_cast<QWindow *>(watched);
    if (!window) {
        return false;
    }

    if (event->type() == QEvent::TouchCancel) {
        m_eatenTouches.remove(window);
        return false;
    }
    if (auto *touch = dynamic_cast<QTouchEvent *>(event)) {
        QSet<int> &eaten = m_eatenTouches[window];
        if (event->type() == QEvent::TouchBegin) {
            eaten.clear();
            if (!guarding()) {
                return false;
            }
            for (const QEventPoint &p : touch->points()) {
                if (!inSensor(window, p.position())) {
                    return false;
                }
            }
            for (const QEventPoint &p : touch->points()) {
                eaten.insert(p.id());
            }
            event->accept();
            return true;
        }
        if (eaten.isEmpty()) {
            return false;
        }
        bool all = true;
        for (const QEventPoint &p : touch->points()) {
            all = all && eaten.contains(p.id());
        }
        for (const QEventPoint &p : touch->points()) {
            if (p.state() == QEventPoint::Released) {
                eaten.remove(p.id());
            }
        }
        if (event->type() == QEvent::TouchEnd) {
            eaten.clear();
        }
        if (all) {
            event->accept();
            return true;
        }
        return false;
    }

    auto *mouse = static_cast<QMouseEvent *>(event);
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) {
        if (m_eatenMouse.contains(window)) {
            event->accept();
            return true;
        }
        if (guarding() && inSensor(window, mouse->position())) {
            m_eatenMouse.insert(window);
            event->accept();
            return true;
        }
        return false;
    }
    if (!m_eatenMouse.contains(window)) {
        return false;
    }
    if (event->type() == QEvent::MouseButtonRelease && mouse->buttons() == Qt::NoButton) {
        m_eatenMouse.remove(window);
    }
    event->accept();
    return true;
}

void Fingerprint::updateInhibit()
{
    if (m_user.isEmpty() || !QFileInfo(UiDir + QStringLiteral("/inhibit")).isDir()) {
        return;
    }
    const QString path = UiDir + QStringLiteral("/inhibit/osk-") + m_user;
    bool covers = false;
    if (m_keyboard && m_keyboard->visible() && m_hasSensor && m_w > 0) {
        if (const QScreen *screen = QGuiApplication::primaryScreen()) {
            const QSize s = screen->size();
            const qreal scale = qMin(s.width(), s.height()) / m_w;
            const qreal sensorBottom = (m_y + m_r) * scale;
            covers = m_keyboard->height() >= qMax(s.width(), s.height()) - sensorBottom;
        }
    }
    if (covers) {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write("osk\n");
        }
        if (!m_inhibitTimer.isActive()) {
            m_inhibitTimer.start();
        }
    } else {
        m_inhibitTimer.stop();
        QFile::remove(path);
    }
}
