#include "keyring.h"

#include "dbusasync.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace DBusAsync;

Q_LOGGING_CATEGORY(lcKeyring, "wild.shell.keyring", QtInfoMsg)

namespace {

const QString SS = QStringLiteral("org.freedesktop.secrets");
const QString SS_PATH = QStringLiteral("/org/freedesktop/secrets");
const QString SS_SERVICE = QStringLiteral("org.freedesktop.Secret.Service");
const QString SS_COLLECTION = QStringLiteral("org.freedesktop.Secret.Collection");
// gnome-keyring's own calls for opening and making a collection with a
// password the caller already has, with no prompt.
const QString GK_INTERNAL = QStringLiteral("org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface");
// The collection PAM would have made; reused if it is already on disk.
const QString LOGIN_PATH = QStringLiteral("/org/freedesktop/secrets/collection/login");

struct Secret {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

} // namespace

Q_DECLARE_METATYPE(Secret)

static QDBusArgument &operator<<(QDBusArgument &arg, const Secret &s)
{
    arg.beginStructure();
    arg << s.session << s.parameters << s.value << s.contentType;
    arg.endStructure();
    return arg;
}

static const QDBusArgument &operator>>(const QDBusArgument &arg, Secret &s)
{
    arg.beginStructure();
    arg >> s.session >> s.parameters >> s.value >> s.contentType;
    arg.endStructure();
    return arg;
}

static QVariant secretFor(const QString &session, const QString &pin)
{
    return QVariant::fromValue(Secret{QDBusObjectPath(session), {}, pin.toUtf8(), QStringLiteral("text/plain")});
}

static QString pathFrom(const QDBusMessage &reply, int index = 0)
{
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() <= index) {
        return {};
    }
    const QString path = reply.arguments().at(index).value<QDBusObjectPath>().path();
    return path == QLatin1String("/") ? QString() : path;
}

Keyring::Keyring(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Secret>();
}

bool Keyring::registerPrompter()
{
    auto bus = QDBusConnection::sessionBus();
    auto *prompter = new RefusingPrompter(this);
    if (!bus.registerObject(QStringLiteral("/org/gnome/keyring/Prompter"), prompter,
                            QDBusConnection::ExportAllSlots)) {
        return false;
    }
    return bus.registerService(QStringLiteral("org.gnome.keyring.SystemPrompter"));
}

void Keyring::open(const QString &pin)
{
    // A plain session: the secret goes over the session bus, which only
    // this user's processes can read, as with any Secret Service client on
    // the phone.
    call(QDBusConnection::sessionBus(), SS, SS_PATH, SS_SERVICE, QStringLiteral("OpenSession"),
         {QStringLiteral("plain"), QVariant::fromValue(QDBusVariant(QString()))}, this,
         [this, pin](const QDBusMessage &reply) {
             const QString session = pathFrom(reply, 1);
             if (session.isEmpty()) {
                 qCWarning(lcKeyring, "no Secret Service session: %s", qPrintable(reply.errorMessage()));
                 return;
             }
             withSession(pin, session);
         });
}

void Keyring::withSession(const QString &pin, const QString &session)
{
    auto bus = QDBusConnection::sessionBus();
    call(bus, SS, SS_PATH, SS_SERVICE, QStringLiteral("ReadAlias"), {QStringLiteral("default")}, this,
         [this, pin, session, bus](const QDBusMessage &reply) {
             const QString collection = pathFrom(reply);
             if (!collection.isEmpty()) {
                 unlock(collection, pin, session);
                 return;
             }
             // No default yet. A login collection from an earlier PAM unlock
             // becomes it; otherwise the PIN makes a new one.
             get(bus, SS, LOGIN_PATH, SS_COLLECTION, QStringLiteral("Locked"), this,
                 [this, pin, session, bus](const QVariant &locked) {
                     if (!locked.isValid()) {
                         create(pin, session);
                         return;
                     }
                     call(bus, SS, SS_PATH, SS_SERVICE, QStringLiteral("SetAlias"),
                          {QStringLiteral("default"), QVariant::fromValue(QDBusObjectPath(LOGIN_PATH))});
                     unlock(LOGIN_PATH, pin, session);
                 });
         });
}

void Keyring::unlock(const QString &collection, const QString &pin, const QString &session)
{
    auto bus = QDBusConnection::sessionBus();
    get(bus, SS, collection, SS_COLLECTION, QStringLiteral("Locked"), this,
        [this, collection, pin, session, bus](const QVariant &locked) {
            if (locked.isValid() && !locked.toBool()) {
                return;
            }
            call(bus, SS, SS_PATH, GK_INTERNAL, QStringLiteral("UnlockWithMasterPassword"),
                 {QVariant::fromValue(QDBusObjectPath(collection)), secretFor(session, pin)}, this,
                 [collection](const QDBusMessage &reply) {
                     if (reply.type() == QDBusMessage::ReplyMessage) {
                         qCInfo(lcKeyring, "opened %s", qPrintable(collection));
                     } else {
                         // Its password is not the PIN (made elsewhere, or
                         // the PIN changed without it).
                         qCWarning(lcKeyring, "could not open %s: %s", qPrintable(collection),
                                   qPrintable(reply.errorMessage()));
                     }
                 });
        });
}

void Keyring::create(const QString &pin, const QString &session)
{
    auto bus = QDBusConnection::sessionBus();
    const QVariantMap props{{QStringLiteral("org.freedesktop.Secret.Collection.Label"), QStringLiteral("Login")}};
    call(bus, SS, SS_PATH, GK_INTERNAL, QStringLiteral("CreateWithMasterPassword"),
         {props, secretFor(session, pin)}, this, [bus](const QDBusMessage &reply) {
             const QString made = pathFrom(reply);
             if (made.isEmpty()) {
                 qCWarning(lcKeyring, "could not make the keyring: %s", qPrintable(reply.errorMessage()));
                 return;
             }
             call(bus, SS, SS_PATH, SS_SERVICE, QStringLiteral("SetAlias"),
                  {QStringLiteral("default"), QVariant::fromValue(QDBusObjectPath(made))});
             qCInfo(lcKeyring, "made %s", qPrintable(made));
         });
}

void RefusingPrompter::BeginPrompting(const QDBusObjectPath &)
{
    refuse();
}

void RefusingPrompter::PerformPrompt(const QDBusObjectPath &, const QString &, const QVariantMap &,
                                     const QString &)
{
    refuse();
}

void RefusingPrompter::StopPrompting(const QDBusObjectPath &)
{
}

void RefusingPrompter::refuse()
{
    qCInfo(lcKeyring, "turned down a keyring prompt from %s", qPrintable(message().service()));
    sendErrorReply(QStringLiteral("org.wildos.Shell.Error.NoPrompt"),
                   QStringLiteral("The keyring opens with the phone's PIN on the lock screen"));
}
