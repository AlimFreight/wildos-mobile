// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"

#include "broker.h"
#include "importers.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>

namespace
{

// Runs work on a thread of its own and hands its result to done on obj's thread.
template<typename T, typename Work, typename Done>
void offThread(QObject *obj, Work work, Done done)
{
    QPointer<QObject> guard(obj);
    QThread *t = QThread::create([guard, work, done]() mutable {
        auto result = std::make_shared<T>(work());
        if (guard) {
            QMetaObject::invokeMethod(guard, [done, result]() mutable { done(std::move(*result)); },
                                      Qt::QueuedConnection);
        }
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

QSettings &settings()
{
    static QSettings s(QDir::home().filePath(".config/authenticator.conf"), QSettings::IniFormat);
    return s;
}

const char *kPinSlot = "pin/slot";
const int kKeepBackups = 10;

// The keyboard's clipboard history leaves out copies marked this way
// (D69, KDE's password manager hint, which other clipboard managers honour).
QMimeData *secretMime(const QString &text)
{
    auto *m = new QMimeData;
    m->setText(text);
    m->setData("x-kde-passwordManagerHint", "secret");
    return m;
}

}

int Accounts::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant Accounts::data(const QModelIndex &index, int role) const
{
    if (!m_entries || index.row() < 0 || index.row() >= m_rows.size()) {
        return {};
    }
    const otp::Entry &e = m_entries->at(m_rows[index.row()]);
    switch (role) {
    case Uuid: return e.uuid();
    case Issuer: return e.issuer();
    case Name: return e.name();
    case Type: return e.type();
    case Code: return m_codes.value(index.row());
    case Period: return e.period();
    case Digits: return e.type() == u"steam" ? 5 : e.digits();
    case Counter: return e.counter();
    }
    return {};
}

QHash<int, QByteArray> Accounts::roleNames() const
{
    return {{Uuid, "uuid"}, {Issuer, "issuer"}, {Name, "name"}, {Type, "type"},
            {Code, "code"}, {Period, "period"}, {Digits, "digits"}, {Counter, "counter"}};
}

void Accounts::setFilter(const QString &f)
{
    if (f == m_filter) {
        return;
    }
    m_filter = f;
    emit filterChanged();
    rebuild();
}

void Accounts::reset(const QList<otp::Entry> *entries)
{
    m_entries = entries;
    rebuild();
}

void Accounts::rebuild()
{
    beginResetModel();
    m_rows.clear();
    const QString f = m_filter.trimmed();
    if (m_entries) {
        QList<int> order;
        for (int i = 0; i < m_entries->size(); ++i) {
            const otp::Entry &e = m_entries->at(i);
            if (f.isEmpty() || e.issuer().contains(f, Qt::CaseInsensitive) || e.name().contains(f, Qt::CaseInsensitive)) {
                order << i;
            }
        }
        const QList<otp::Entry> &all = *m_entries;
        std::stable_sort(order.begin(), order.end(), [&all](int a, int b) {
            const int c = QString::localeAwareCompare(all[a].issuer(), all[b].issuer());
            return c != 0 ? c < 0 : QString::localeAwareCompare(all[a].name(), all[b].name()) < 0;
        });
        m_rows = order;
    }
    m_codes.clear();
    endResetModel();
    refresh();
    emit countChanged();
}

void Accounts::refresh()
{
    if (!m_entries) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QStringList codes;
    for (int i : std::as_const(m_rows)) {
        codes << otp::code(m_entries->at(i), now).value_or(QString());
    }
    for (int i = 0; i < codes.size(); ++i) {
        if (codes[i] != m_codes.value(i)) {
            m_codes = codes;
            emit dataChanged(index(0), index(int(m_rows.size()) - 1), {Code});
            return;
        }
    }
    m_codes = codes;
}

Authenticator::Authenticator(QObject *parent) : QObject(parent)
{
    m_state = QFileInfo::exists(vaultPath()) ? QStringLiteral("locked") : QStringLiteral("setup");
    m_clipboardTimer.setSingleShot(true);
    connect(&m_clipboardTimer, &QTimer::timeout, this, &Authenticator::clearClipboard);
    probePin();
}

Authenticator::~Authenticator()
{
    clearClipboard();
}

QString Authenticator::vaultPath() const
{
    return QDir::home().filePath("vault.json");
}

bool Authenticator::documentsAvailable() const
{
    // The files:documents permission binds the folder into the sandbox.
    return QFileInfo(documentsFolder()).isDir();
}

QString Authenticator::documentsFolder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

bool Authenticator::backupsOn() const
{
    return settings().value("backups/on", true).toBool();
}

void Authenticator::setBackupsOn(bool on)
{
    settings().setValue("backups/on", on);
    emit settingsChanged();
}

QString Authenticator::lastBackup() const
{
    const QDateTime t = settings().value("backups/last").toDateTime();
    return t.isValid() ? QLocale().toString(t, QLocale::ShortFormat) : QString();
}

int Authenticator::lockAfter() const
{
    return settings().value("lock/after", 60).toInt();
}

void Authenticator::setLockAfter(int seconds)
{
    settings().setValue("lock/after", seconds);
    emit settingsChanged();
}

bool Authenticator::pinUnlockOn() const
{
    return m_pinSupported && !settings().value(kPinSlot).toString().isEmpty();
}

void Authenticator::setPendingUri(const QString &uri)
{
    m_pendingUri = uri;
    emit pendingUriChanged();
}

void Authenticator::setState(const QString &s)
{
    if (s != m_state) {
        m_state = s;
        emit stateChanged();
    }
}

void Authenticator::setBusy(bool b)
{
    if (b != m_busy) {
        m_busy = b;
        emit busyChanged();
    }
}

void Authenticator::setError(const QString &e)
{
    m_error = e;
    emit errorChanged();
}

void Authenticator::create(const QString &password)
{
    if (m_busy || m_state != u"setup") {
        return;
    }
    if (password.size() < 8) {
        setError(tr("Use at least 8 characters."));
        return;
    }
    setError({});
    setBusy(true);
    struct Made { crypto::SecureBytes key; std::optional<QJsonObject> slot; };
    offThread<Made>(this, [password] {
        Made m{crypto::SecureBytes(crypto::randomBytes(32)), std::nullopt};
        m.slot = vault::passwordSlot(m.key, password);
        return m;
    }, [this](Made m) {
        setBusy(false);
        if (!m.slot) {
            setError(tr("The vault could not be made."));
            return;
        }
        m_master = std::move(m.key);
        m_slots = QJsonArray{*m.slot};
        m_content = vault::Content();
        m_content.extra = QJsonObject{{"version", 3}};
        if (!save()) {
            m_master.wipe();
            return;
        }
        m_accounts.reset(&m_content.entries);
        emit contentChanged();
        setState("unlocked");
    });
}

void Authenticator::unlock(const QString &password)
{
    if (m_busy || m_state != u"locked") {
        return;
    }
    QFile f(vaultPath());
    if (!f.open(QIODevice::ReadOnly)) {
        setError(tr("The vault could not be read."));
        return;
    }
    QString why;
    auto file = vault::File::parse(f.readAll(), &why);
    if (!file || !file->encrypted) {
        setError(why.isEmpty() ? tr("The vault is damaged.") : why);
        return;
    }
    setError({});
    setBusy(true);
    const vault::File copy = *file;
    offThread<std::optional<crypto::SecureBytes>>(this, [copy, password] {
        return vault::unwrapWithPassword(copy, password);
    }, [this, copy](std::optional<crypto::SecureBytes> key) {
        setBusy(false);
        if (!key) {
            setError(tr("That is not the password."));
            return;
        }
        opened(copy, std::move(*key));
    });
}

void Authenticator::opened(vault::File file, crypto::SecureBytes key)
{
    QString why;
    auto content = vault::open(file, key, &why);
    if (!content) {
        setError(why);
        return;
    }
    m_master = std::move(key);
    m_slots = file.keySlots;
    m_content = std::move(*content);
    m_accounts.reset(&m_content.entries);
    emit contentChanged();
    setState("unlocked");
}

void Authenticator::lock()
{
    if (m_state != u"unlocked") {
        return;
    }
    m_accounts.reset(nullptr);
    m_content = vault::Content();
    m_master.wipe();
    m_slots = QJsonArray();
    m_lastTick = QDateTime();
    clearClipboard();
    emit contentChanged();
    setState("locked");
}

void Authenticator::changePassword(const QString &current, const QString &next)
{
    if (m_busy || m_state != u"unlocked") {
        return;
    }
    if (next.size() < 8) {
        setError(tr("Use at least 8 characters."));
        return;
    }
    QFile f(vaultPath());
    if (!f.open(QIODevice::ReadOnly)) {
        setError(tr("The vault could not be read."));
        return;
    }
    const auto file = vault::File::parse(f.readAll(), nullptr);
    if (!file) {
        setError(tr("The vault is damaged."));
        return;
    }
    setError({});
    setBusy(true);
    const vault::File copy = *file;
    const crypto::SecureBytes master = m_master;
    offThread<std::optional<QJsonObject>>(this, [copy, current, next, master]() -> std::optional<QJsonObject> {
        if (!vault::unwrapWithPassword(copy, current)) {
            return std::nullopt;
        }
        return vault::passwordSlot(master, next);
    }, [this](std::optional<QJsonObject> slot) {
        setBusy(false);
        if (!slot) {
            setError(tr("The current password is not right."));
            return;
        }
        QJsonArray keySlots{*slot};
        for (const QJsonValue &s : std::as_const(m_slots)) {
            if (s.toObject().value("type").toInt() != vault::Password) {
                keySlots.append(s);
            }
        }
        m_slots = keySlots;
        if (save()) {
            emit passwordChanged();
        }
    });
}

// Unlock with the phone's PIN. The runtime's keystore (a proposed platform
// level 2 service, docs/platform.md) checks the PIN in the shell and hands
// back a key that only this app gets; a vault slot holds the master key
// wrapped by it, like Aegis' biometric slot on Android.
void Authenticator::probePin()
{
    if (!broker::available()) {
        return;
    }
    broker::call(this, {{"op", "keystore"}, {"action", "probe"}}, [this](const QJsonObject &r) {
        m_pinSupported = r.value("ok").toBool();
        emit pinChanged();
    });
}

void Authenticator::unlockWithPin()
{
    const QString slot = settings().value(kPinSlot).toString();
    if (m_busy || m_state != u"locked" || slot.isEmpty()) {
        return;
    }
    setBusy(true);
    broker::call(this, {{"op", "keystore"}, {"action", "get"}, {"reason", tr("To open your sign-in codes.")}},
                 [this, slot](const QJsonObject &r) {
        setBusy(false);
        if (!r.value("ok").toBool()) {
            setError(r.value("error").toString() == u"cancelled" ? QString() : tr("The phone did not unlock the vault. Use your password."));
            return;
        }
        crypto::SecureBytes wrap(QByteArray::fromHex(r.value("key").toString().toLatin1()));
        QFile f(vaultPath());
        if (!f.open(QIODevice::ReadOnly)) {
            return;
        }
        const auto file = vault::File::parse(f.readAll(), nullptr);
        if (!file) {
            return;
        }
        auto key = vault::unwrapWithKey(*file, slot, wrap);
        if (!key) {
            setError(tr("The phone's key no longer opens the vault. Use your password, then turn PIN unlock on again."));
            return;
        }
        opened(*file, std::move(*key));
    });
}

void Authenticator::setPinUnlock(bool on)
{
    if (m_state != u"unlocked" || !m_pinSupported) {
        return;
    }
    QJsonArray kept;
    for (const QJsonValue &s : std::as_const(m_slots)) {
        if (s.toObject().value("type").toInt() != vault::Biometric) {
            kept.append(s);
        }
    }
    if (!on) {
        m_slots = kept;
        settings().remove(kPinSlot);
        save();
        broker::call(this, {{"op", "keystore"}, {"action", "forget"}}, [](const QJsonObject &) {});
        emit pinChanged();
        return;
    }
    setBusy(true);
    broker::call(this, {{"op", "keystore"}, {"action", "get"}, {"reason", tr("To open your sign-in codes with your PIN.")}},
                 [this, kept](const QJsonObject &r) {
        setBusy(false);
        if (!r.value("ok").toBool()) {
            emit pinChanged();
            return;
        }
        crypto::SecureBytes wrap(QByteArray::fromHex(r.value("key").toString().toLatin1()));
        const auto slot = vault::rawSlot(m_master, wrap, vault::Biometric);
        if (!slot) {
            return;
        }
        m_slots = kept;
        m_slots.append(*slot);
        if (save()) {
            settings().setValue(kPinSlot, slot->value("uuid").toString());
        }
        emit pinChanged();
    });
}

bool Authenticator::save()
{
    const auto bytes = vault::serialise(m_content, m_master, m_slots);
    QSaveFile f(vaultPath());
    if (!bytes || !f.open(QIODevice::WriteOnly)) {
        setError(tr("Your change could not be saved."));
        return false;
    }
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(*bytes);
    if (!f.commit()) {
        setError(tr("Your change could not be saved: the phone may be full."));
        return false;
    }
    if (backupsOn()) {
        backup(exportBytes());
    }
    return true;
}

// A vault for another phone: only the password slots, since a key held by
// this phone's keystore means nothing anywhere else.
QByteArray Authenticator::exportBytes() const
{
    QJsonArray keySlots;
    for (const QJsonValue &s : m_slots) {
        if (s.toObject().value("type").toInt() == vault::Password) {
            keySlots.append(s);
        }
    }
    return vault::serialise(m_content, m_master, keySlots).value_or(QByteArray());
}

// Aegis' automatic backups: a copy of the encrypted vault after every
// change, in a folder the person can copy off the phone, the last ten kept.
void Authenticator::backup(const QByteArray &bytes)
{
    if (!documentsAvailable() || bytes.isEmpty()) {
        return;
    }
    QDir dir(documentsFolder() + "/Authenticator backups");
    dir.mkpath(".");
    const QString name = "aegis-backup-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".json";
    QSaveFile f(dir.filePath(name));
    if (!f.open(QIODevice::WriteOnly)) {
        return;
    }
    // Encrypted, but nobody else on the phone needs to read it.
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    f.write(bytes);
    if (!f.commit()) {
        return;
    }
    const QFileInfoList all = dir.entryInfoList({"aegis-backup-*.json"}, QDir::Files, QDir::Name | QDir::Reversed);
    for (int i = kKeepBackups; i < all.size(); ++i) {
        QFile::remove(all[i].absoluteFilePath());
    }
    settings().setValue("backups/last", QDateTime::currentDateTime());
    emit settingsChanged();
}

void Authenticator::exportVault()
{
    if (m_state != u"unlocked") {
        return;
    }
    if (!documentsAvailable()) {
        setError(tr("Authenticator cannot reach your Documents folder."));
        return;
    }
    const QString path = documentsFolder() + "/aegis-export-"
                         + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".json";
    QSaveFile f(path);
    const QByteArray bytes = exportBytes();
    if (bytes.isEmpty() || !f.open(QIODevice::WriteOnly) || !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || f.write(bytes) != bytes.size() || !f.commit()) {
        setError(tr("The export could not be written."));
        return;
    }
    emit exported(path);
}

int Authenticator::merge(const QList<otp::Entry> &incoming, int *duplicates)
{
    int added = 0;
    for (const otp::Entry &e : incoming) {
        const bool known = std::any_of(m_content.entries.cbegin(), m_content.entries.cend(), [&e](const otp::Entry &o) {
            return otp::normaliseSecret(o.secret()) == otp::normaliseSecret(e.secret()) && o.type() == e.type()
                && o.issuer() == e.issuer() && o.name() == e.name();
        });
        if (known) {
            ++*duplicates;
            continue;
        }
        m_content.entries.append(e);
        ++added;
    }
    return added;
}

int Authenticator::addText(const QString &text)
{
    if (m_state != u"unlocked") {
        return 0;
    }
    const QString t = text.trimmed();
    importers::Result r;
    if (t.startsWith(u"otpauth-migration:", Qt::CaseInsensitive)) {
        r = importers::readGoogleMigration(t);
    } else if (t.startsWith(u"otpauth:", Qt::CaseInsensitive)) {
        QString why;
        if (auto e = otp::fromUri(t, &why)) {
            r.entries << *e;
        } else {
            r.error = why;
        }
    } else {
        r.error = tr("Paste a link that starts with otpauth://. Sites show one under their QR code, often behind \"Can't scan it?\".");
    }
    if (r.entries.isEmpty()) {
        setError(r.error.isEmpty() ? r.skipped.value(0) : r.error);
        return 0;
    }
    int duplicates = 0;
    const int added = merge(r.entries, &duplicates);
    if (added > 0) {
        save();
        m_accounts.reset(&m_content.entries);
        emit contentChanged();
    }
    setError(added == 0 ? tr("You already have this account.") : QString());
    emit imported(added, duplicates, r.skipped);
    return added;
}

bool Authenticator::addManual(const QString &issuer, const QString &name, const QString &secret, const QString &type,
                              const QString &algorithm, int digits, int period)
{
    if (m_state != u"unlocked") {
        return false;
    }
    otp::Entry e = otp::make(type, name.trimmed(), issuer.trimmed(), secret, algorithm, digits, period, 0);
    if (const QString p = e.problem(); !p.isEmpty()) {
        setError(p == u"the secret is not valid Base32" ? tr("That key is not right. It uses the letters A to Z and the digits 2 to 7.")
                                                        : tr("This code cannot be used: %1.").arg(p));
        return false;
    }
    m_content.entries.append(e);
    save();
    m_accounts.reset(&m_content.entries);
    emit contentChanged();
    setError({});
    return true;
}

QString Authenticator::clipboardText() const
{
    return QGuiApplication::clipboard()->text().trimmed();
}

void Authenticator::edit(const QString &uuid, const QString &issuer, const QString &name)
{
    for (otp::Entry &e : m_content.entries) {
        if (e.uuid() == uuid) {
            e.setIssuer(issuer.trimmed());
            e.setName(name.trimmed());
            save();
            m_accounts.reset(&m_content.entries);
            return;
        }
    }
}

void Authenticator::remove(const QString &uuid)
{
    const auto n = m_content.entries.removeIf([&uuid](const otp::Entry &e) { return e.uuid() == uuid; });
    if (n > 0) {
        save();
        m_accounts.reset(&m_content.entries);
        emit contentChanged();
    }
}

void Authenticator::nextHotp(const QString &uuid)
{
    for (otp::Entry &e : m_content.entries) {
        if (e.uuid() == uuid && e.type() == u"hotp") {
            e.setCounter(e.counter() + 1);
            save();
            m_accounts.refresh();
            return;
        }
    }
}

QVariantMap Authenticator::details(const QString &uuid) const
{
    for (const otp::Entry &e : m_content.entries) {
        if (e.uuid() == uuid) {
            return {{"uuid", e.uuid()}, {"issuer", e.issuer()}, {"name", e.name()}, {"type", e.type()},
                    {"algorithm", e.algorithm()}, {"digits", e.type() == u"steam" ? 5 : e.digits()},
                    {"period", e.period()}, {"counter", double(e.counter())}};
        }
    }
    return {};
}

void Authenticator::copyCode(const QString &uuid)
{
    for (const otp::Entry &e : std::as_const(m_content.entries)) {
        if (e.uuid() != uuid) {
            continue;
        }
        const auto c = otp::code(e, QDateTime::currentSecsSinceEpoch());
        if (!c) {
            return;
        }
        m_copiedText = *c;
        QGuiApplication::clipboard()->setMimeData(secretMime(*c));
        // A code is good for one period; leave it no longer than that.
        m_clipboardTimer.start(30'000);
        emit copied(e.issuer().isEmpty() ? e.name() : e.issuer());
        return;
    }
}

void Authenticator::clearClipboard()
{
    m_clipboardTimer.stop();
    if (m_copiedText.isEmpty()) {
        return;
    }
    QClipboard *cb = QGuiApplication::clipboard();
    if (cb->ownsClipboard() || cb->text() == m_copiedText) {
        cb->clear();
    }
    m_copiedText.clear();
}

void Authenticator::tick()
{
    // A frozen app runs no timers and may never be told it left the screen,
    // so a gap between ticks is time away: lock as if it had been told.
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (m_lastTick.isValid() && m_lastTick.secsTo(now) >= std::max(lockAfter(), 5)) {
        m_lastTick = QDateTime();
        lock();
        return;
    }
    m_lastTick = now;
    m_accounts.refresh();
}

void Authenticator::setActive(bool active)
{
    if (!active) {
        m_leftAt = QDateTime::currentDateTimeUtc();
        // The runtime freezes background apps after 10 s (D57, wildos-perfd).
        // A frozen app cannot hand its copy to the app pasting it, so the
        // paste would hang; take the code back just before that.
        if (m_clipboardTimer.isActive() && m_clipboardTimer.remainingTime() > 8'000) {
            m_clipboardTimer.start(8'000);
        }
        if (lockAfter() == 0) {
            lock();
        }
        return;
    }
    // While frozen no timer runs, so the time away is measured on return.
    if (m_leftAt.isValid() && m_leftAt.secsTo(QDateTime::currentDateTimeUtc()) >= lockAfter()) {
        lock();
    }
    m_leftAt = QDateTime();
    m_accounts.refresh();
}

QVariantList Authenticator::importableFiles() const
{
    QVariantList out;
    if (!documentsAvailable()) {
        return out;
    }
    QDir docs(documentsFolder());
    const QStringList patterns{"*.json", "*.2fas", "*.bin", "*.txt", "*.aes"};
    QFileInfoList files = docs.entryInfoList(patterns, QDir::Files, QDir::Time);
    for (const QFileInfo &fi : std::as_const(files)) {
        if (fi.size() > 8 * 1024 * 1024 || fi.fileName().startsWith("aegis-export-")) {
            continue;
        }
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const importers::Format fmt = importers::detect(f.readAll());
        if (fmt == importers::Format::Unknown) {
            continue;
        }
        out << QVariantMap{{"path", fi.absoluteFilePath()},
                           {"name", fi.fileName()},
                           {"kind", importers::formatName(fmt)},
                           {"password", importers::needsPassword(fmt)},
                           {"when", QLocale().toString(fi.lastModified().date(), QLocale::ShortFormat)}};
    }
    // Our own exports last: importing them back is rarely what someone means.
    for (const QFileInfo &fi : docs.entryInfoList({"aegis-export-*.json"}, QDir::Files, QDir::Time)) {
        out << QVariantMap{{"path", fi.absoluteFilePath()}, {"name", fi.fileName()},
                           {"kind", importers::formatName(importers::Format::AegisEncrypted)}, {"password", true},
                           {"when", QLocale().toString(fi.lastModified().date(), QLocale::ShortFormat)}};
    }
    return out;
}

void Authenticator::importFile(const QString &path, const QString &password)
{
    if (m_busy || m_state != u"unlocked") {
        return;
    }
    // Only files in Documents; QML never hands over another path.
    if (!QFileInfo(path).canonicalFilePath().startsWith(QFileInfo(documentsFolder()).canonicalFilePath() + '/')) {
        return;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 8 * 1024 * 1024) {
        setError(tr("That file could not be read."));
        return;
    }
    const QByteArray bytes = f.readAll();
    if (importers::needsPassword(importers::detect(bytes)) && password.isEmpty()) {
        emit importNeedsPassword(path, false);
        return;
    }
    setError({});
    setBusy(true);
    offThread<importers::Result>(this, [bytes, password] { return importers::read(bytes, password); },
                                 [this, path](importers::Result r) {
        setBusy(false);
        if (r.wrongPassword) {
            emit importNeedsPassword(path, true);
            return;
        }
        if (!r.error.isEmpty()) {
            setError(r.error);
            return;
        }
        int duplicates = 0;
        const int added = merge(r.entries, &duplicates);
        if (added > 0) {
            save();
            m_accounts.reset(&m_content.entries);
            emit contentChanged();
        }
        emit imported(added, duplicates, r.skipped);
    });
}
