#include "secrets.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QFile>
#include <QFutureWatcher>
#include <QProcess>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <cstdlib>
#include <cstring>
#include <pwd.h>
#include <security/pam_appl.h>
#include <unistd.h>

namespace {
const QString HELPER = "/usr/libexec/wild-settings/wild-settings-helper";
const QString SS = "org.freedesktop.secrets";
const QString SS_PATH = "/org/freedesktop/secrets";
const QString SS_SERVICE = "org.freedesktop.Secret.Service";
const QString SS_ITEM = "org.freedesktop.Secret.Item";
const QString PROPS = "org.freedesktop.DBus.Properties";
const QString NM = "org.freedesktop.NetworkManager";
const QString NM_CONN = "org.freedesktop.NetworkManager.Settings.Connection";
const int UNLOCK_MS = 60 * 1000;

struct Secret {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

using NmSettings = QMap<QString, QVariantMap>;

struct Conversation {
    QByteArray pin;
};

int converse(int count, const struct pam_message **msg, struct pam_response **resp, void *data)
{
    auto *conv = static_cast<Conversation *>(data);
    auto *replies = static_cast<pam_response *>(calloc(size_t(count), sizeof(pam_response)));
    if (!replies) {
        return PAM_BUF_ERR;
    }
    for (int i = 0; i < count; ++i) {
        if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF || msg[i]->msg_style == PAM_PROMPT_ECHO_ON) {
            replies[i].resp = strdup(conv->pin.constData());
        }
    }
    *resp = replies;
    return PAM_SUCCESS;
}

// The same check the lock screen makes (the wild-shell PAM service).
bool pinIsRight(const QByteArray &pin)
{
    const passwd *pw = getpwuid(getuid());
    if (!pw) {
        return false;
    }
    Conversation data{pin};
    pam_conv conv{converse, &data};
    pam_handle_t *handle = nullptr;
    if (pam_start("wild-shell", pw->pw_name, &conv, &handle) != PAM_SUCCESS) {
        return false;
    }
    const int rc = pam_authenticate(handle, 0);
    pam_end(handle, rc);
    return rc == PAM_SUCCESS;
}

// Where a saved password is for, in words, from its attributes.
QString placeOf(const QMap<QString, QString> &attrs, const QString &label)
{
    for (const char *k : {"server", "host", "domain", "origin_url", "signon_realm", "url", "service"}) {
        const QString v = attrs.value(k);
        if (!v.isEmpty()) {
            return v;
        }
    }
    return label;
}
} // namespace

const QDBusArgument &operator>>(const QDBusArgument &arg, Secret &s)
{
    arg.beginStructure();
    arg >> s.session >> s.parameters >> s.value >> s.contentType;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const Secret &s)
{
    arg.beginStructure();
    arg << s.session << s.parameters << s.value << s.contentType;
    arg.endStructure();
    return arg;
}

Q_DECLARE_METATYPE(Secret)

Secrets::Secrets(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Secret>();
    qDBusRegisterMetaType<QMap<QDBusObjectPath, Secret>>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
    qDBusRegisterMetaType<NmSettings>();
}

QString Secrets::summary() const
{
    const int n = m_items.size() + m_wifi.size();
    if (!m_available && m_wifi.isEmpty()) {
        return tr("No password store on this phone");
    }
    return n == 1 ? tr("1 password, on this phone only") : tr("%1 passwords, on this phone only").arg(n);
}

QString Secrets::openSession()
{
    if (!m_session.isEmpty()) {
        return m_session;
    }
    QDBusInterface svc(SS, SS_PATH, SS_SERVICE, QDBusConnection::sessionBus());
    // "plain" sends secrets unencrypted over the session bus, which only
    // this user's processes can read; the bus is local to the phone.
    QDBusMessage r = svc.call("OpenSession", "plain", QVariant::fromValue(QDBusVariant(QString())));
    if (r.type() == QDBusMessage::ReplyMessage && r.arguments().size() == 2) {
        m_session = r.arguments().at(1).value<QDBusObjectPath>().path();
    }
    return m_session;
}

void Secrets::refresh()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // gnome-keyring is started on demand by D-Bus activation.
    m_available = bus.interface()->isServiceRegistered(SS).value()
        || bus.interface()->activatableServiceNames().value().contains(SS);
    m_items.clear();
    m_locked = false;
    if (m_available) {
        QDBusInterface svc(SS, SS_PATH, SS_SERVICE, bus);
        QDBusMessage r = svc.call("SearchItems", QVariant::fromValue(QMap<QString, QString>()));
        if (r.type() == QDBusMessage::ReplyMessage && r.arguments().size() == 2) {
            QList<QDBusObjectPath> all;
            const QDBusArgument unlockedArg = r.arguments().at(0).value<QDBusArgument>();
            const QDBusArgument lockedArg = r.arguments().at(1).value<QDBusArgument>();
            QList<QDBusObjectPath> unl, lck;
            unlockedArg >> unl;
            lockedArg >> lck;
            m_locked = !lck.isEmpty();
            all = unl + lck;
            for (const QDBusObjectPath &p : all) {
                QDBusInterface props(SS, p.path(), PROPS, bus);
                QDBusReply<QVariantMap> pr = props.call("GetAll", SS_ITEM);
                if (!pr.isValid()) {
                    continue;
                }
                const QVariantMap m = pr.value();
                QMap<QString, QString> attrs;
                m.value("Attributes").value<QDBusArgument>() >> attrs;
                // NetworkManager's own entries are listed with Wi-Fi below;
                // the keyring's master entries are not passwords people saved.
                if (attrs.contains("setting-name") || attrs.value("xdg:schema") == "org.gnome.keyring.Note") {
                    continue;
                }
                const QString label = m.value("Label").toString();
                m_items << QVariantMap{
                    {"path", p.path()},
                    {"label", label},
                    {"place", placeOf(attrs, label)},
                    {"user", attrs.value("username", attrs.value("user", attrs.value("account")))},
                    {"app", attrs.value("application", attrs.value("xdg:schema"))},
                    {"created", QDateTime::fromSecsSinceEpoch(m.value("Created").toLongLong())},
                    {"locked", m.value("Locked").toBool()},
                };
            }
        }
    }
    std::sort(m_items.begin(), m_items.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("place").toString().localeAwareCompare(b.toMap().value("place").toString()) < 0;
    });
    const QString collection = m_available ? defaultCollection() : QString();
    m_keyringReady = false;
    if (!collection.isEmpty()) {
        QDBusInterface props(SS, collection, PROPS, bus);
        QDBusReply<QVariant> locked = props.call("Get", "org.freedesktop.Secret.Collection", "Locked");
        m_keyringReady = locked.isValid() && !locked.value().toBool();
    }
    loadWifi();
    emit changed();
}

QString Secrets::defaultCollection()
{
    QDBusInterface svc(SS, SS_PATH, SS_SERVICE, QDBusConnection::sessionBus());
    QDBusReply<QDBusObjectPath> r = svc.call("ReadAlias", "default");
    return r.isValid() && r.value().path() != "/" ? r.value().path() : QString();
}

namespace {
const QString KEYRING_INTERNAL = "org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface";
}

// Opens the default collection with the PIN over D-Bus, as the shell does
// after each unlock (D90), or makes it ("Login") the way the shell would if
// it is missing. Then moves across items from the "Wild OS" collection
// that wild-settings 0.5.6 and 0.5.7 made, and deletes that one.
bool Secrets::openKeyring(const QString &pin)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusInterface svc(SS, SS_PATH, SS_SERVICE, bus);
    QDBusInterface internal(SS, SS_PATH, KEYRING_INTERNAL, bus);
    const QString session = openSession();
    if (session.isEmpty()) {
        return false;
    }
    const Secret master{QDBusObjectPath(session), QByteArray(), pin.toUtf8(), QStringLiteral("text/plain")};
    const QString old = "/org/freedesktop/secrets/collection/Wild_5fOS";
    QString login = defaultCollection();
    if (login.isEmpty() || login == old) {
        QVariantMap props{{"org.freedesktop.Secret.Collection.Label", QStringLiteral("Login")}};
        QDBusReply<QDBusObjectPath> made = internal.call("CreateWithMasterPassword", props, QVariant::fromValue(master));
        if (!made.isValid()) {
            return false;
        }
        login = made.value().path();
        svc.call("SetAlias", "default", QVariant::fromValue(QDBusObjectPath(login)));
    } else {
        QDBusMessage r = internal.call("UnlockWithMasterPassword", QVariant::fromValue(QDBusObjectPath(login)),
                                       QVariant::fromValue(master));
        if (r.type() != QDBusMessage::ReplyMessage) {
            return false;
        }
    }
    QDBusInterface loginProps(SS, login, PROPS, bus);
    QDBusReply<QVariant> loginLocked = loginProps.call("Get", "org.freedesktop.Secret.Collection", "Locked");
    QDBusInterface oldProps(SS, old, PROPS, bus);
    QDBusReply<QVariant> oldItems = oldProps.call("Get", "org.freedesktop.Secret.Collection", "Items");
    if (!oldItems.isValid() || !loginLocked.isValid() || loginLocked.value().toBool()) {
        return true;
    }
    // The old collection's password is the PIN it was made with.
    internal.call("UnlockWithMasterPassword", QVariant::fromValue(QDBusObjectPath(old)), QVariant::fromValue(master));
    QList<QDBusObjectPath> items;
    oldItems.value().value<QDBusArgument>() >> items;
    QDBusInterface target(SS, login, "org.freedesktop.Secret.Collection", bus);
    bool moved = true;
    for (const QDBusObjectPath &p : items) {
        QDBusInterface item(SS, p.path(), SS_ITEM, bus);
        QDBusInterface itemProps(SS, p.path(), PROPS, bus);
        QDBusReply<QVariantMap> all = itemProps.call("GetAll", SS_ITEM);
        QDBusMessage got = item.call("GetSecret", QVariant::fromValue(QDBusObjectPath(session)));
        if (!all.isValid() || got.type() != QDBusMessage::ReplyMessage || got.arguments().isEmpty()) {
            moved = false;
            continue;
        }
        Secret s;
        got.arguments().at(0).value<QDBusArgument>() >> s;
        QMap<QString, QString> attrs;
        all.value().value("Attributes").value<QDBusArgument>() >> attrs;
        QVariantMap props{{"org.freedesktop.Secret.Item.Label", all.value().value("Label")},
                          {"org.freedesktop.Secret.Item.Attributes", QVariant::fromValue(attrs)}};
        QDBusMessage made = target.call("CreateItem", props, QVariant::fromValue(s), true);
        moved = moved && made.type() == QDBusMessage::ReplyMessage;
    }
    if (moved) {
        QDBusInterface(SS, old, "org.freedesktop.Secret.Collection", bus).call("Delete");
    }
    return true;
}

void Secrets::loadWifi()
{
    m_wifi.clear();
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusInterface settings(NM, "/org/freedesktop/NetworkManager/Settings", "org.freedesktop.NetworkManager.Settings", bus);
    QDBusReply<QList<QDBusObjectPath>> list = settings.call("ListConnections");
    if (!list.isValid()) {
        return;
    }
    for (const QDBusObjectPath &p : list.value()) {
        QDBusInterface conn(NM, p.path(), NM_CONN, bus);
        QDBusMessage r = conn.call("GetSettings");
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) {
            continue;
        }
        NmSettings s;
        r.arguments().at(0).value<QDBusArgument>() >> s;
        if (s.value("connection").value("type").toString() != "802-11-wireless") {
            continue;
        }
        const QVariantMap wsec = s.value("802-11-wireless-security");
        const QString keyMgmt = wsec.value("key-mgmt").toString();
        // Open networks and the phone's own hotspot have nothing to show here.
        if (keyMgmt.isEmpty() || s.value("802-11-wireless").value("mode").toString() == "ap") {
            continue;
        }
        m_wifi << QVariantMap{
            {"path", p.path()},
            {"ssid", QString::fromUtf8(s.value("802-11-wireless").value("ssid").toByteArray())},
            {"security", keyMgmt == "sae" ? QStringLiteral("WPA3") : keyMgmt == "wpa-eap" ? QStringLiteral("Enterprise") : QStringLiteral("WPA2")},
        };
    }
    std::sort(m_wifi.begin(), m_wifi.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("ssid").toString().localeAwareCompare(b.toMap().value("ssid").toString()) < 0;
    });
}

bool Secrets::unlocked() const
{
    return m_unlockedAt.isValid() && m_unlockedAt.elapsed() < UNLOCK_MS;
}

void Secrets::checkPin(const QString &pin)
{
    if (m_checking) {
        return;
    }
    m_checking = true;
    emit unlockedChanged();
    auto *w = new QFutureWatcher<bool>(this);
    connect(w, &QFutureWatcher<bool>::finished, this, [this, w, pin] {
        const bool ok = w->result();
        m_checking = false;
        if (ok) {
            m_unlockedAt.start();
            if (openKeyring(pin)) {
                refresh();
            }
            QTimer::singleShot(UNLOCK_MS + 50, this, &Secrets::unlockedChanged);
        }
        emit unlockedChanged();
        emit pinChecked(ok);
        w->deleteLater();
    });
    w->setFuture(QtConcurrent::run(pinIsRight, pin.toUtf8()));
}

void Secrets::changeDiskPin(const QString &oldPin, const QString &newPin, const QString &type,
                            const std::function<void(bool, const QString &)> &done)
{
    if (!QFile::exists(HELPER)) {
        // No encrypted data partition to keep in step (a desktop session).
        done(true, QString());
        return;
    }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) {
        const QString why = QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        done(st == QProcess::NormalExit && code == 0, why.section('\n', -1));
    });
    p->start("pkexec", {HELPER, "disk-pin", type});
    p->write((oldPin + '\n' + newPin + '\n').toUtf8());
    p->closeWriteChannel();
}

void Secrets::changePin(const QString &oldPin, const QString &newPin, const QString &type)
{
    // The disk first: it proves the old PIN, and a phone whose disk and lock
    // screen PINs differ would ask for two PINs at every start.
    changeDiskPin(oldPin, newPin, type, [this, oldPin, newPin](bool ok, const QString &why) {
        if (!ok) {
            emit pinChanged(false, why.isEmpty() ? tr("The PIN did not open the disk.") : why);
            return;
        }
        changeAccountPin(oldPin, newPin);
    });
}

void Secrets::changeAccountPin(const QString &oldPin, const QString &newPin)
{
    // pam_unix cannot write /etc/shadow from an unprivileged process, so the
    // change goes through passwd (setuid, PAM service passwd), which asks for
    // the current PIN and the new one twice on standard input. Then the
    // default collection's password is changed to the new PIN over D-Bus, as
    // the shell opens it with the PIN at each unlock (D90).
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p, oldPin, newPin](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromUtf8(p->readAllStandardOutput() + p->readAllStandardError());
        p->deleteLater();
        if (st == QProcess::NormalExit && code == 0) {
            const QString collection = defaultCollection();
            const QString session = openSession();
            bool keyring = collection.isEmpty();
            if (!collection.isEmpty() && !session.isEmpty()) {
                const Secret original{QDBusObjectPath(session), QByteArray(), oldPin.toUtf8(), QStringLiteral("text/plain")};
                const Secret master{QDBusObjectPath(session), QByteArray(), newPin.toUtf8(), QStringLiteral("text/plain")};
                QDBusInterface internal(SS, SS_PATH, KEYRING_INTERNAL, QDBusConnection::sessionBus());
                QDBusMessage r = internal.call("ChangeWithMasterPassword", QVariant::fromValue(QDBusObjectPath(collection)),
                                               QVariant::fromValue(original), QVariant::fromValue(master));
                keyring = r.type() == QDBusMessage::ReplyMessage;
                if (!keyring) {
                    // Debian's common-password has pam_gnome_keyring, which may
                    // have changed it already during passwd: the new PIN opening
                    // it means it did.
                    QDBusMessage again = internal.call("ChangeWithMasterPassword", QVariant::fromValue(QDBusObjectPath(collection)),
                                                       QVariant::fromValue(master), QVariant::fromValue(master));
                    keyring = again.type() == QDBusMessage::ReplyMessage;
                }
            }
            emit pinChanged(true, keyring ? QString() : tr("Saved passwords still open with the old PIN."));
            return;
        }
        QString why;
        for (const QString &line : out.split('\n')) {
            const QString l = line.trimmed();
            if (l.startsWith("passwd:") || l.startsWith("BAD PASSWORD")) {
                why = l;
            }
        }
        // The disk already takes the new PIN: put the old one back, so both
        // still agree.
        const QString oldType = QSettings("wildos", "shell").value("lock/type", "pin").toString();
        changeDiskPin(newPin, oldPin, oldType, [this, why](bool, const QString &) { emit pinChanged(false, why); });
    });
    p->start("passwd", {});
    p->write((oldPin + '\n' + newPin + '\n' + newPin + '\n').toUtf8());
    p->closeWriteChannel();
}

void Secrets::lock()
{
    m_unlockedAt.invalidate();
    emit unlockedChanged();
}

QString Secrets::reveal(const QString &path)
{
    if (!unlocked()) {
        return {};
    }
    if (path.startsWith("/org/freedesktop/NetworkManager/")) {
        QDBusInterface conn(NM, path, NM_CONN, QDBusConnection::systemBus());
        QDBusMessage r = conn.call("GetSecrets", "802-11-wireless-security");
        if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) {
            return {};
        }
        NmSettings s;
        r.arguments().at(0).value<QDBusArgument>() >> s;
        const QVariantMap w = s.value("802-11-wireless-security");
        return w.value("psk", w.value("wep-key0")).toString();
    }
    const QString session = openSession();
    if (session.isEmpty()) {
        return {};
    }
    QDBusInterface item(SS, path, SS_ITEM, QDBusConnection::sessionBus());
    QDBusMessage r = item.call("GetSecret", QVariant::fromValue(QDBusObjectPath(session)));
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) {
        return {};
    }
    Secret s;
    r.arguments().at(0).value<QDBusArgument>() >> s;
    return QString::fromUtf8(s.value);
}

bool Secrets::remove(const QString &path)
{
    bool ok = false;
    if (path.startsWith("/org/freedesktop/NetworkManager/")) {
        // Forgetting the password means forgetting the network, as on Android.
        QDBusInterface conn(NM, path, NM_CONN, QDBusConnection::systemBus());
        ok = QDBusReply<void>(conn.call("Delete")).isValid();
    } else {
        QDBusInterface item(SS, path, SS_ITEM, QDBusConnection::sessionBus());
        QDBusMessage r = item.call("Delete");
        ok = r.type() == QDBusMessage::ReplyMessage;
    }
    refresh();
    return ok;
}

namespace {
QMap<QString, QString> toAttrs(const QVariantMap &m)
{
    QMap<QString, QString> out;
    for (auto it = m.begin(); it != m.end(); ++it) {
        out.insert(it.key(), it.value().toString());
    }
    return out;
}
} // namespace

bool Secrets::store(const QString &label, const QVariantMap &attributes, const QString &secret)
{
    const QString session = openSession();
    if (session.isEmpty() || !m_keyringReady) {
        return false;
    }
    QVariantMap props;
    props.insert("org.freedesktop.Secret.Item.Label", label);
    props.insert("org.freedesktop.Secret.Item.Attributes", QVariant::fromValue(toAttrs(attributes)));
    Secret s{QDBusObjectPath(session), QByteArray(), secret.toUtf8(), QStringLiteral("text/plain")};
    QDBusInterface collection(SS, "/org/freedesktop/secrets/aliases/default", "org.freedesktop.Secret.Collection",
                              QDBusConnection::sessionBus());
    QDBusMessage r = collection.call("CreateItem", props, QVariant::fromValue(s), true);
    refresh();
    return r.type() == QDBusMessage::ReplyMessage;
}

QString Secrets::lookup(const QVariantMap &attributes)
{
    const QString session = openSession();
    if (session.isEmpty()) {
        return {};
    }
    QDBusInterface svc(SS, SS_PATH, SS_SERVICE, QDBusConnection::sessionBus());
    QDBusMessage r = svc.call("SearchItems", QVariant::fromValue(toAttrs(attributes)));
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().size() != 2) {
        return {};
    }
    QList<QDBusObjectPath> unl, lck;
    r.arguments().at(0).value<QDBusArgument>() >> unl;
    r.arguments().at(1).value<QDBusArgument>() >> lck;
    // A locked item would need gnome-keyring's own prompt, which nothing
    // on the phone can show; the PIN opens the keyring instead.
    if (unl.isEmpty()) {
        return {};
    }
    QDBusInterface item(SS, unl.first().path(), SS_ITEM, QDBusConnection::sessionBus());
    QDBusMessage g = item.call("GetSecret", QVariant::fromValue(QDBusObjectPath(session)));
    if (g.type() != QDBusMessage::ReplyMessage || g.arguments().isEmpty()) {
        return {};
    }
    Secret s;
    g.arguments().at(0).value<QDBusArgument>() >> s;
    return QString::fromUtf8(s.value);
}
