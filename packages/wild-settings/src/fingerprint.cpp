#include "fingerprint.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <pwd.h>
#include <unistd.h>

static const QString Service = QStringLiteral("net.reactivated.Fprint");
static const QString ManagerPath = QStringLiteral("/net/reactivated/Fprint/Manager");
static const QString ManagerIface = QStringLiteral("net.reactivated.Fprint.Manager");
static const QString DeviceIface = QStringLiteral("net.reactivated.Fprint.Device");
static const QString UiDir = QStringLiteral("/run/wildos-fp-ui");

// fprintd stores a print per finger name; a new one takes the first free
// name, the fingers people use most first.
static const QStringList FingerNames = {
    "right-index-finger", "right-thumb", "left-index-finger", "left-thumb", "right-middle-finger",
    "left-middle-finger", "right-ring-finger", "left-ring-finger", "right-little-finger", "left-little-finger",
};

namespace {

void call(QObject *ctx, const QString &path, const QString &iface, const QString &method,
          const QVariantList &args, std::function<void(const QDBusMessage &)> done)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(Service, path, iface, method);
    msg.setArguments(args);
    // An enrollment's polkit check can wait on fprintd's own start.
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 30000), ctx);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, ctx, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

bool isError(const QDBusMessage &m) { return m.type() != QDBusMessage::ReplyMessage; }

} // namespace

Fingerprint::Fingerprint(QObject *parent)
    : QObject(parent)
    , m_names("wildos", "fingerprints")
{
    if (const passwd *pw = getpwuid(getuid())) {
        m_user = QString::fromLocal8Bit(pw->pw_name);
    }
    m_reread.setSingleShot(true);
    m_reread.setInterval(30);
    connect(&m_reread, &QTimer::timeout, this, &Fingerprint::readState);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reread, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reread, qOverload<>(&QTimer::start));
    auto *names = new QDBusServiceWatcher(Service, QDBusConnection::systemBus(),
                                          QDBusServiceWatcher::WatchForRegistration, this);
    connect(names, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        if (m_device.isEmpty()) {
            refresh();
        }
    });
    refresh();
}

QVariantList Fingerprint::fingers() const
{
    QStringList order = m_enrolled;
    std::stable_sort(order.begin(), order.end(), [this](const QString &a, const QString &b) {
        return m_names.value("added/" + a, 0).toLongLong() < m_names.value("added/" + b, 0).toLongLong();
    });
    QVariantList out;
    for (const QString &f : std::as_const(order)) {
        out.append(QVariantMap{{"finger", f}, {"name", name(f)}});
    }
    return out;
}

QString Fingerprint::name(const QString &finger) const
{
    const QString n = m_names.value("names/" + finger).toString();
    if (!n.isEmpty()) {
        return n;
    }
    return tr("Finger %1").arg(m_enrolled.indexOf(finger) + 1);
}

void Fingerprint::rename(const QString &finger, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) {
        return;
    }
    m_names.setValue("names/" + finger, n);
    m_names.sync();
    emit fingersChanged();
}

void Fingerprint::haptic(const QString &event)
{
    static const QStringList known = {"toggle", "success", "error"};
    if (!known.contains(event)) {
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("/org/sigxcpu/Feedback"),
                                                    QStringLiteral("org.sigxcpu.Feedback"),
                                                    QStringLiteral("TriggerFeedback"));
    // "quiet" so it only ever vibrates; feedbackd's own profile still wins.
    m << QStringLiteral("org.wildos.Settings") << QStringLiteral("wildos-") + event
      << QVariantMap{{QStringLiteral("profile"), QStringLiteral("quiet")}} << -1;
    QDBusConnection::sessionBus().send(m);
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
        const bool was = available();
        if (device != m_device) {
            auto bus = QDBusConnection::systemBus();
            if (!m_device.isEmpty()) {
                bus.disconnect(Service, m_device, DeviceIface, "EnrollStatus", this,
                               SLOT(onEnrollStatus(QString,bool)));
            }
            m_device = device;
            if (!m_device.isEmpty()) {
                bus.connect(Service, m_device, DeviceIface, "EnrollStatus", this,
                            SLOT(onEnrollStatus(QString,bool)));
                call(this, m_device, "org.freedesktop.DBus.Properties", "Get",
                     {DeviceIface, QStringLiteral("num-enroll-stages")}, [this](const QDBusMessage &r) {
                         if (!isError(r) && !r.arguments().isEmpty()) {
                             const int n = r.arguments().first().value<QDBusVariant>().variant().toInt();
                             if (n > 0) {
                                 m_stages = n;
                             }
                         }
                     });
            }
        }
        if (was != available()) {
            emit availableChanged();
        }
        if (m_device.isEmpty()) {
            return;
        }
        call(this, m_device, DeviceIface, "ListEnrolledFingers", {m_user}, [this](const QDBusMessage &r) {
            // NoEnrolledPrints is an error, not an empty list.
            const QStringList list = isError(r) || r.arguments().isEmpty() ? QStringList()
                                                                          : r.arguments().first().toStringList();
            if (list != m_enrolled) {
                m_enrolled = list;
                emit fingersChanged();
            }
        });
    });
}

void Fingerprint::setStep(Step step)
{
    if (step == m_step) {
        return;
    }
    m_step = step;
    emit busyChanged();
}

void Fingerprint::claimThen(std::function<void()> next)
{
    setStep(Working);
    call(this, m_device, DeviceIface, "Claim", {QString()}, [this, next](const QDBusMessage &reply) {
        if (isError(reply)) {
            qWarning("fingerprint: claim refused: %s %s", qPrintable(reply.errorName()),
                     qPrintable(reply.errorMessage()));
            setStep(Idle);
            emit enrollFinished(false, QStringLiteral("busy"), QString());
            return;
        }
        next();
    });
}

void Fingerprint::releaseThen(std::function<void()> next)
{
    call(this, m_device, DeviceIface, "Release", {}, [this, next](const QDBusMessage &) {
        setStep(Idle);
        refresh();
        if (next) {
            next();
        }
    });
}

void Fingerprint::enroll()
{
    if (!available() || busy()) {
        return;
    }
    m_finger.clear();
    for (const QString &f : FingerNames) {
        if (!m_enrolled.contains(f)) {
            m_finger = f;
            break;
        }
    }
    if (m_finger.isEmpty() || m_enrolled.size() >= maxFingers()) {
        emit enrollFinished(false, QStringLiteral("full"), QString());
        return;
    }
    m_passed = 0;
    m_total = 0;
    m_remaining = -1;
    setProgress(0);
    claimThen([this] {
        call(this, m_device, DeviceIface, "EnrollStart", {m_finger}, [this](const QDBusMessage &reply) {
            if (isError(reply)) {
                qWarning("fingerprint: enroll refused: %s %s", qPrintable(reply.errorName()),
                         qPrintable(reply.errorMessage()));
                releaseThen([this] { emit enrollFinished(false, QStringLiteral("failed"), QString()); });
                return;
            }
            setStep(Enrolling);
        });
    });
}

void Fingerprint::cancel()
{
    if (m_step != Enrolling) {
        return;
    }
    setStep(Working);
    call(this, m_device, DeviceIface, "EnrollStop", {}, [this](const QDBusMessage &) { releaseThen({}); });
}

void Fingerprint::remove(const QString &finger)
{
    if (!available() || busy() || !m_enrolled.contains(finger)) {
        return;
    }
    claimThen([this, finger] {
        call(this, m_device, DeviceIface, "DeleteEnrolledFinger", {finger}, [this, finger](const QDBusMessage &reply) {
            if (isError(reply)) {
                qWarning("fingerprint: delete refused: %s", qPrintable(reply.errorMessage()));
            } else {
                m_names.remove("names/" + finger);
                m_names.remove("added/" + finger);
                m_names.sync();
            }
            releaseThen([this, finger] { emit removed(finger); });
        });
    });
}

void Fingerprint::onEnrollStatus(const QString &result, bool done)
{
    if (m_step != Enrolling) {
        return;
    }
    if (result == QLatin1String("enroll-stage-passed")) {
        readState();
        // fprintd's check for a finger already enrolled ends in a stage
        // passed before any touch, before the bridge's enroll has even
        // begun; a real stage comes with the bridge's count of what is left.
        if (m_op != QLatin1String("enroll") || m_stateRemaining < 0) {
            return;
        }
        ++m_passed;
        readState();
        // Without the bridge's count, fprintd's stages, never quite full
        // until the sensor says it is done.
        if (m_total <= 0) {
            setProgress(qMin(0.95, qreal(m_passed) / qMax(1, m_stages)));
        }
        emit enrollStatus(QStringLiteral("passed"));
    } else if (result == QLatin1String("enroll-retry-scan")) {
        emit enrollStatus(QStringLiteral("retry"));
    } else if (result == QLatin1String("enroll-swipe-too-short")) {
        emit enrollStatus(QStringLiteral("short"));
    } else if (result == QLatin1String("enroll-finger-not-centered")) {
        emit enrollStatus(QStringLiteral("centre"));
    } else if (result == QLatin1String("enroll-remove-and-retry")) {
        emit enrollStatus(QStringLiteral("remove"));
    }
    if (!done) {
        return;
    }
    const bool ok = result == QLatin1String("enroll-completed");
    const QString why = ok ? QString()
        : result == QLatin1String("enroll-duplicate") ? QStringLiteral("duplicate")
        : result == QLatin1String("enroll-data-full") ? QStringLiteral("full")
        : QStringLiteral("failed");
    const QString finger = m_finger;
    if (ok) {
        setProgress(1);
        m_names.setValue("added/" + finger, QDateTime::currentMSecsSinceEpoch());
        // The first free "Finger N", counting the names already given.
        QStringList used;
        for (const QString &f : std::as_const(m_enrolled)) {
            used << name(f);
        }
        int n = 1;
        while (used.contains(tr("Finger %1").arg(n))) {
            ++n;
        }
        m_names.setValue("names/" + finger, tr("Finger %1").arg(n));
        m_names.sync();
    }
    setStep(Working);
    call(this, m_device, DeviceIface, "EnrollStop", {}, [this, ok, why, finger](const QDBusMessage &) {
        releaseThen([this, ok, why, finger] { emit enrollFinished(ok, why, finger); });
    });
}

void Fingerprint::setProgress(qreal p)
{
    if (qFuzzyCompare(p + 1, m_progress + 1)) {
        return;
    }
    m_progress = p;
    emit progressChanged();
}

void Fingerprint::watchState()
{
    if (m_watcher.directories().isEmpty() && QFileInfo(UiDir).isDir()) {
        m_watcher.addPath(UiDir);
    }
    readState();
}

void Fingerprint::readState()
{
    const QString file = UiDir + QStringLiteral("/state.json");
    if (QFileInfo::exists(file) && !m_watcher.files().contains(file)) {
        m_watcher.addPath(file);
    }
    const bool was = available();
    QFile reason(UiDir + QStringLiteral("/off-reason"));
    m_refused = reason.open(QIODevice::ReadOnly) && reason.readAll().trimmed() == "data-check";
    QFile f(file);
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly)) {
        o = QJsonDocument::fromJson(f.readAll()).object();
    }
    const bool has = o.value("r").toDouble() > 0 && o.value("w").toDouble() > 0;
    const qreal x = o.value("x").toDouble(), y = o.value("y").toDouble(), r = o.value("r").toDouble();
    const qreal w = o.value("w").toDouble(1080);
    const bool down = o.value("finger").toBool();
    if (has != m_hasSensor || x != m_x || y != m_y || r != m_r || w != m_w || down != m_fingerDown) {
        m_hasSensor = has;
        m_x = x, m_y = y, m_r = r, m_w = w;
        m_fingerDown = down;
        emit sensorChanged();
    }
    if (was != available()) {
        emit availableChanged();
    }

    // The bridge's count of touches still wanted, after each accepted one:
    // the first sets the whole (that touch and the ones left).
    m_op = o.value("op").toString();
    m_stateRemaining = o.value("remaining").toInt(-1);
    if (m_step == Enrolling && m_op == QLatin1String("enroll") && o.contains("remaining")) {
        const int remaining = o.value("remaining").toInt(-1);
        if (remaining >= 0 && remaining != m_remaining && m_passed > 0) {
            m_remaining = remaining;
            m_total = qMax(m_total, remaining + m_passed);
            setProgress(m_total > 0 ? qreal(m_total - remaining) / m_total : 0);
        }
    }
}
