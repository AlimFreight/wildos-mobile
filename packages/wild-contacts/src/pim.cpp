#include "pim.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace
{

const char *SERVICE = "org.wildos.Pim";
const char *PATH = "/org/wildos/Pim";

QVariant readArgument(const QDBusArgument &arg);

QVariant plain(const QVariant &v)
{
    if (v.metaType() == QMetaType::fromType<QDBusVariant>()) {
        return plain(v.value<QDBusVariant>().variant());
    }
    if (v.metaType() == QMetaType::fromType<QDBusArgument>()) {
        return readArgument(v.value<QDBusArgument>());
    }
    return v;
}

QVariant readArgument(const QDBusArgument &arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::BasicType:
        return arg.asVariant();
    case QDBusArgument::VariantType: {
        QDBusVariant dv;
        arg >> dv;
        return plain(dv.variant());
    }
    case QDBusArgument::MapType: {
        QVariantMap m;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QString key;
            arg >> key;
            m.insert(key, readArgument(arg));
            arg.endMapEntry();
        }
        arg.endMap();
        return m;
    }
    case QDBusArgument::ArrayType: {
        QVariantList l;
        arg.beginArray();
        while (!arg.atEnd()) {
            l << readArgument(arg);
        }
        arg.endArray();
        return l;
    }
    case QDBusArgument::StructureType: {
        QVariantList l;
        arg.beginStructure();
        while (!arg.atEnd()) {
            l << readArgument(arg);
        }
        arg.endStructure();
        return l;
    }
    default:
        return {};
    }
}

// D-Bus has no null; QML hands over undefined fields as invalid variants.
QVariant clean(const QVariant &v)
{
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        QVariantMap out;
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it) {
            if (it.value().isValid() && !it.value().isNull()) {
                out.insert(it.key(), clean(it.value()));
            }
        }
        return out;
    }
    if (v.metaType() == QMetaType::fromType<QVariantList>()) {
        QVariantList out;
        for (const QVariant &e : v.toList()) {
            if (e.isValid()) {
                out << clean(e);
            }
        }
        return out;
    }
    if (v.metaType() == QMetaType::fromType<double>() && v.toDouble() == qint64(v.toDouble())) {
        return QVariant::fromValue(qint64(v.toDouble()));
    }
    return v;
}

QString downloads()
{
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

}

Pim::Pim(QObject *parent) : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(SERVICE, PATH, "org.wildos.Pim.Contacts", "Changed", this, SLOT(onChanged()));
    bus.connect(SERVICE, PATH, "org.wildos.Pim.Accounts", "Changed", this, SLOT(onChanged()));
    // Starts the store if it is not running yet (D-Bus activation).
    const QDBusMessage ping = call("org.wildos.Pim.Contacts", "Groups");
    m_available = ping.type() == QDBusMessage::ReplyMessage;
}

void Pim::onChanged()
{
    bump();
}

void Pim::bump()
{
    ++m_revision;
    emit changed();
}

QDBusMessage Pim::call(const QString &iface, const QString &method, const QVariantList &args)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, iface, method);
    for (const QVariant &a : args) {
        msg << clean(a);
    }
    const QDBusMessage r = QDBusConnection::sessionBus().call(msg, QDBus::Block, 10000);
    const bool ok = r.type() == QDBusMessage::ReplyMessage;
    if (ok != m_available) {
        m_available = ok;
        emit availableChanged();
    }
    if (!ok) {
        qWarning("wild-contacts: %s.%s: %s", qPrintable(iface), qPrintable(method), qPrintable(r.errorMessage()));
    }
    return r;
}

static QVariant first(const QDBusMessage &r)
{
    return r.arguments().isEmpty() ? QVariant() : plain(r.arguments().first());
}

QVariantList Pim::list(const QVariantMap &query) { return first(call("org.wildos.Pim.Contacts", "List", {query})).toList(); }
QVariantMap Pim::get(const QString &id) { return first(call("org.wildos.Pim.Contacts", "Get", {id})).toMap(); }
QString Pim::save(const QVariantMap &contact) { return first(call("org.wildos.Pim.Contacts", "Save", {contact})).toString(); }
void Pim::remove(const QString &id) { call("org.wildos.Pim.Contacts", "Delete", {QStringList{id}}); }
void Pim::setStarred(const QString &id, bool starred) { call("org.wildos.Pim.Contacts", "SetStarred", {id, starred}); }
QVariantList Pim::favourites() { return first(call("org.wildos.Pim.Contacts", "Favourites", {0})).toList(); }
QStringList Pim::groups() { return first(call("org.wildos.Pim.Contacts", "Groups")).toStringList(); }
QVariantList Pim::books() { return first(call("org.wildos.Pim.Contacts", "AddressBooks")).toList(); }
QVariantMap Pim::ownCard() { return first(call("org.wildos.Pim.Contacts", "OwnCard")).toMap(); }
QVariantList Pim::accounts() { return first(call("org.wildos.Pim.Accounts", "List")).toList(); }
void Pim::removeAccount(const QString &id) { call("org.wildos.Pim.Accounts", "Remove", {id}); }
void Pim::syncNow(const QString &id) { call("org.wildos.Pim.Accounts", "SyncNow", {id}); }

void Pim::saveOwnCard(const QVariantMap &card)
{
    call("org.wildos.Pim.Contacts", "SaveOwnCard", {card});
    // The lock screen shows your name with your medical information.
    const QString name = card.value("given").toString() + u' ' + card.value("family").toString();
    if (!name.trimmed().isEmpty()) {
        setEmergency("medical/name", name.trimmed());
    }
    bump();
}

QVariantList Pim::vcfFiles()
{
    QList<QFileInfo> found;
    for (const QString &dir : {downloads(), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)}) {
        QDirIterator it(dir, {"*.vcf", "*.VCF", "*.vcard"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            found << QFileInfo(it.next());
        }
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });
    QVariantList out;
    for (const QFileInfo &f : std::as_const(found)) {
        out << QVariantMap{{"path", f.absoluteFilePath()}, {"name", f.fileName()},
                           {"folder", f.dir().dirName()}, {"when", f.lastModified().toMSecsSinceEpoch()},
                           {"size", f.size()}};
    }
    return out;
}

int Pim::importFile(const QString &path)
{
    QString p = path;
    if (p.startsWith(QLatin1String("file:"))) {
        p = QUrl(p).toLocalFile();
    }
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024 * 1024) {
        return -1;
    }
    const QDBusMessage r = call("org.wildos.Pim.Contacts", "ImportVCard", {QString::fromUtf8(f.readAll()), QString()});
    if (r.type() != QDBusMessage::ReplyMessage) {
        return -1;
    }
    bump();
    return first(r).toStringList().size();
}

QString Pim::exportToDownloads(const QStringList &ids, const QString &name)
{
    const QString text = first(call("org.wildos.Pim.Contacts", "ExportVCard", {ids})).toString();
    if (text.isEmpty()) {
        return {};
    }
    QString base = name;
    base.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|]")), QStringLiteral(" "));
    QDir().mkpath(downloads());
    QString path = downloads() + "/" + base.trimmed() + ".vcf";
    for (int i = 2; QFile::exists(path); ++i) {
        path = QStringLiteral("%1/%2 (%3).vcf").arg(downloads(), base.trimmed()).arg(i);
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return {};
    }
    f.write(text.toUtf8());
    return path;
}

void Pim::addAccount(const QString &url, const QString &user, const QString &password)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(SERVICE, PATH, "org.wildos.Pim.Accounts", "Add");
    msg << url << user << password;
    // Finding the address books takes a few round trips to the server.
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 120000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            emit accountFailed(r.error().type() == QDBusError::Other || r.error().name().startsWith("org.wildos")
                                   ? r.error().message()
                                   : tr("Contacts and calendars are not running."));
        } else {
            emit accountAdded(r.value());
            bump();
        }
    });
}

QVariantMap Pim::emergency()
{
    QSettings s("wildos", "emergency");
    QVariantList contacts;
    for (const QString &entry : s.value("contacts").toStringList()) {
        contacts << QVariantMap{{"name", entry.section(u'|', 0, 0).trimmed()}, {"number", entry.section(u'|', 1).trimmed()}};
    }
    QVariantMap out{{"showOnLockScreen", s.value("showOnLockScreen", true).toBool()}, {"contacts", contacts},
                    {"organDonor", s.value("medical/organDonor", false).toBool()}};
    for (const char *k : {"name", "bloodType", "allergies", "medications", "conditions", "notes"}) {
        out.insert(QLatin1String(k), s.value(QStringLiteral("medical/") + QLatin1String(k)).toString());
    }
    return out;
}

void Pim::setEmergency(const QString &key, const QVariant &value)
{
    QSettings s("wildos", "emergency");
    // An empty field is "not filled in", which the lock screen leaves out.
    if (value.typeId() == QMetaType::QString && value.toString().trimmed().isEmpty()) {
        s.remove(key);
    } else {
        s.setValue(key, value);
    }
    s.sync();
    bump();
}

void Pim::addEmergencyContact(const QString &name, const QString &number)
{
    QSettings s("wildos", "emergency");
    QStringList list = s.value("contacts").toStringList();
    const QString entry = name.trimmed() + u'|' + number.trimmed();
    if (!list.contains(entry)) {
        list << entry;
    }
    s.setValue("contacts", list);
    s.sync();
    bump();
}

void Pim::removeEmergencyContact(const QString &number)
{
    QSettings s("wildos", "emergency");
    QStringList list = s.value("contacts").toStringList();
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const QString &e) { return e.section(u'|', 1).trimmed() == number.trimmed(); }),
               list.end());
    s.setValue("contacts", list);
    s.sync();
    bump();
}

void Pim::open(const QString &url)
{
    QDesktopServices::openUrl(QUrl(url));
}
