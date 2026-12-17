#include "appscope.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QProcess>

namespace {

struct Property {
    QString name;
    QDBusVariant value;
};

struct AuxUnit {
    QString name;
    QList<Property> properties;
};

} // namespace

Q_DECLARE_METATYPE(Property)
Q_DECLARE_METATYPE(AuxUnit)

static QDBusArgument &operator<<(QDBusArgument &arg, const Property &p)
{
    arg.beginStructure();
    arg << p.name << p.value;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, Property &p)
{
    arg.beginStructure();
    arg >> p.name >> p.value;
    arg.endStructure();
    return arg;
}

static QDBusArgument &operator<<(QDBusArgument &arg, const AuxUnit &u)
{
    arg.beginStructure();
    arg << u.name << u.properties;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, AuxUnit &u)
{
    arg.beginStructure();
    arg >> u.name >> u.properties;
    arg.endStructure();
    return arg;
}

QString AppScope::escape(const QString &name)
{
    QString out;
    const QByteArray utf8 = name.toUtf8();
    for (int i = 0; i < utf8.size(); ++i) {
        const char c = utf8.at(i);
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                           || c == ':' || c == '_' || (c == '.' && i > 0);
        if (plain) {
            out += QLatin1Char(c);
        } else if (c == '/') {
            out += QLatin1Char('-');
        } else {
            out += QStringLiteral("\\x%1").arg(uint(uchar(c)), 2, 16, QLatin1Char('0'));
        }
    }
    return out;
}

void AppScope::stop(const QString &desktopId)
{
    // systemctl matches unit names with fnmatch, which reads the escape's
    // backslash as its own; "?" stands for it.
    const QString pattern = QStringLiteral("app-wild-%1-*.scope").arg(escape(desktopId).replace(QLatin1Char('\\'), QLatin1Char('?')));
    qInfo("%s ignored being closed; stopping %s", qPrintable(desktopId), qPrintable(pattern));
    QProcess::startDetached("systemctl", {"--user", "stop", pattern});
}

bool AppScope::launch(const QString &desktopId, const QString &program, const QStringList &args,
                      const QString &workingDirectory)
{
    static const bool registered = [] {
        qDBusRegisterMetaType<Property>();
        qDBusRegisterMetaType<QList<Property>>();
        qDBusRegisterMetaType<AuxUnit>();
        qDBusRegisterMetaType<QList<AuxUnit>>();
        return true;
    }();
    Q_UNUSED(registered);

    qint64 pid = 0;
    const QString dir = workingDirectory.isEmpty() ? QDir::homePath() : workingDirectory;
    if (!QProcess::startDetached(program, args, dir, &pid) || pid <= 0) {
        qWarning("could not start %s for %s", qPrintable(program), qPrintable(desktopId));
        return false;
    }

    const QString unit = QStringLiteral("app-wild-%1-%2.scope").arg(escape(desktopId)).arg(pid);
    QList<Property> props = {
        {"Description", QDBusVariant(desktopId)},
        {"PIDs", QDBusVariant(QVariant::fromValue(QList<uint>{uint(pid)}))},
        {"Slice", QDBusVariant(QStringLiteral("app.slice"))},
        {"CollectMode", QDBusVariant(QStringLiteral("inactive-or-failed"))},
    };
    QDBusMessage msg = QDBusMessage::createMethodCall("org.freedesktop.systemd1", "/org/freedesktop/systemd1",
                                                      "org.freedesktop.systemd1.Manager", "StartTransientUnit");
    msg << unit << QStringLiteral("fail") << QVariant::fromValue(props) << QVariant::fromValue(QList<AuxUnit>());
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg));
    QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [w, unit] {
        if (w->isError()) {
            // The app still runs, in the shell's own cgroup.
            qWarning("could not make %s: %s", qPrintable(unit), qPrintable(w->error().message()));
        }
        w->deleteLater();
    });
    return true;
}
