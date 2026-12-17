#include "sys.h"

#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStorageInfo>

Sys::Sys(QObject *parent)
    : QObject(parent)
{
}

QVariantMap Sys::run(const QString &program, const QStringList &args, int timeoutMs)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForStarted(1000)) {
        return {{"code", -1}, {"out", QString()}, {"err", QStringLiteral("%1 is not installed").arg(program)}};
    }
    p.closeWriteChannel();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(500);
        return {{"code", -1}, {"out", QString()}, {"err", QStringLiteral("%1 took too long").arg(program)}};
    }
    return {{"code", p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1},
            {"out", QString::fromUtf8(p.readAllStandardOutput())},
            {"err", QString::fromUtf8(p.readAllStandardError())}};
}

void Sys::start(const QString &program, const QStringList &args, const QJSValue &callback,
                const QVariantMap &env, const QString &input)
{
    auto *p = new QProcess(this);
    if (!env.isEmpty()) {
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for (auto it = env.begin(); it != env.end(); ++it) {
            e.insert(it.key(), it.value().toString());
        }
        p->setProcessEnvironment(e);
    }
    QJSValue cb = callback;
    auto done = [this, p, cb](int code) mutable {
        if (cb.isCallable()) {
            QJSEngine *engine = qjsEngine(this);
            if (engine) {
                QJSValue r = engine->newObject();
                r.setProperty("code", code);
                r.setProperty("out", QString::fromUtf8(p->readAllStandardOutput()));
                r.setProperty("err", QString::fromUtf8(p->readAllStandardError()));
                cb.call({r});
            }
        }
        p->deleteLater();
    };
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) mutable {
        done(st == QProcess::NormalExit ? code : -1);
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) mutable {
        if (e == QProcess::FailedToStart) {
            done(-1);
        }
    });
    p->start(program, args);
    if (!input.isEmpty()) {
        p->write(input.toUtf8());
    }
    p->closeWriteChannel();
}

bool Sys::has(const QString &program) const
{
    return !QStandardPaths::findExecutable(program).isEmpty()
        || !QStandardPaths::findExecutable(program, {"/usr/sbin", "/usr/libexec"}).isEmpty();
}

QString Sys::home() const { return QDir::homePath(); }

QString Sys::configDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

QString Sys::dataDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString Sys::runtimeDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
}

double Sys::fileTime(const QString &path) const
{
    const QFileInfo f(path);
    return f.exists() ? double(f.lastModified().toMSecsSinceEpoch()) : 0;
}

bool Sys::exists(const QString &path) const { return QFileInfo::exists(path); }

QString Sys::readFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

bool Sys::writeFile(const QString &path, const QString &text, bool priv)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (priv) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    f.write(text.toUtf8());
    return true;
}

bool Sys::removeFile(const QString &path)
{
    return QFile::remove(path);
}

QStringList Sys::listDir(const QString &path, const QString &filter) const
{
    QDir d(path);
    return d.entryList(filter.isEmpty() ? QStringList() : QStringList{filter},
                       QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

bool Sys::emptyDir(const QString &path)
{
    const QString home = QDir::homePath();
    const QString abs = QFileInfo(path).canonicalFilePath();
    if (abs.isEmpty() || !abs.startsWith(home + "/") || abs == configDir()
        || abs.startsWith(configDir() + "/")) {
        return false;
    }
    QDir d(abs);
    bool ok = true;
    for (const QFileInfo &fi : d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
        if (fi.isDir() && !fi.isSymLink()) {
            ok = QDir(fi.absoluteFilePath()).removeRecursively() && ok;
        } else {
            ok = QFile::remove(fi.absoluteFilePath()) && ok;
        }
    }
    return ok;
}

QVariantMap Sys::disk(const QString &path) const
{
    QStorageInfo s(path);
    return {{"total", double(s.bytesTotal())}, {"free", double(s.bytesAvailable())}};
}

QString Sys::size(double bytes) const
{
    if (bytes < 1000) {
        return tr("%1 bytes").arg(qint64(bytes));
    }
    const char *units[] = {"KB", "MB", "GB", "TB"};
    int u = -1;
    while (bytes >= 1000 && u < 3) {
        bytes /= 1000;
        ++u;
    }
    return QStringLiteral("%1 %2").arg(QString::number(bytes, 'f', bytes < 10 ? 1 : 0), units[u]);
}

bool Sys::shellCan(const QString &key) const
{
    const QString text = readFile(runtimeDir() + "/wildos/shell-capabilities");
    for (const QString &line : text.split('\n')) {
        const QString l = line.trimmed();
        if (l == key + "=true" || l == key + "=1") {
            return true;
        }
    }
    return false;
}

QString Sys::gsetting(const QString &schema, const QString &key) const
{
    QProcess p;
    p.start("gsettings", {"get", schema, key});
    if (!p.waitForFinished(2000) || p.exitCode() != 0) {
        return {};
    }
    QString v = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    if (v.startsWith("uint32 ")) {
        v = v.mid(7);
    }
    if (v.size() >= 2 && v.startsWith('\'') && v.endsWith('\'')) {
        v = v.mid(1, v.size() - 2);
    }
    return v;
}

bool Sys::setGsetting(const QString &schema, const QString &key, const QString &value)
{
    return QProcess::execute("gsettings", {"set", schema, key, value}) == 0;
}

QString Sys::osRelease(const QString &key) const
{
    for (const QString &line : readFile("/etc/os-release").split('\n')) {
        if (line.startsWith(key + "=")) {
            QString v = line.mid(key.size() + 1).trimmed();
            if (v.size() >= 2 && (v.startsWith('"') || v.startsWith('\''))) {
                v = v.mid(1, v.size() - 2);
            }
            return v;
        }
    }
    return {};
}

IniFile::IniFile(QObject *parent)
    : QObject(parent)
{
    m_reread.setSingleShot(true);
    m_reread.setInterval(150);
    connect(&m_reread, &QTimer::timeout, this, [this] {
        if (m_settings) {
            m_settings->sync();
        }
        watch();
        ++m_revision;
        emit changed();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reread, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reread, qOverload<>(&QTimer::start));
}

QString IniFile::path() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wildos/" + m_name + ".conf";
}

void IniFile::setName(const QString &name)
{
    if (name == m_name) {
        return;
    }
    m_name = name;
    m_settings = std::make_unique<QSettings>(path(), QSettings::IniFormat);
    watch();
    ++m_revision;
    emit nameChanged();
    emit changed();
}

void IniFile::watch()
{
    const QString dir = QFileInfo(path()).absolutePath();
    QDir().mkpath(dir);
    if (!m_watcher.directories().contains(dir)) {
        m_watcher.addPath(dir);
    }
    if (QFileInfo::exists(path()) && !m_watcher.files().contains(path())) {
        m_watcher.addPath(path());
    }
}

QVariant IniFile::value(const QString &key, const QVariant &fallback) const
{
    return m_settings ? m_settings->value(key, fallback) : fallback;
}

bool IniFile::boolValue(const QString &key, bool fallback) const
{
    const QVariant v = value(key, fallback);
    return v.typeId() == QMetaType::QString ? v.toString() == "true" : v.toBool();
}

QStringList IniFile::listValue(const QString &key, const QStringList &fallback) const
{
    if (!m_settings || !m_settings->contains(key)) {
        return fallback;
    }
    const QVariant v = m_settings->value(key);
    if (v.typeId() == QMetaType::QString) {
        const QString s = v.toString();
        return s.isEmpty() ? QStringList() : QStringList{s};
    }
    return v.toStringList();
}

void IniFile::setValue(const QString &key, const QVariant &value)
{
    if (!m_settings) {
        return;
    }
    QVariant v = value;
    if (v.typeId() == QMetaType::QVariantList) {
        v = v.toStringList();
    }
    m_settings->setValue(key, v);
    m_settings->sync();
    ++m_revision;
    emit changed();
}

void IniFile::remove(const QString &key)
{
    if (!m_settings) {
        return;
    }
    m_settings->remove(key);
    m_settings->sync();
    ++m_revision;
    emit changed();
}

QStringList IniFile::childKeys(const QString &group) const
{
    if (!m_settings) {
        return {};
    }
    m_settings->beginGroup(group);
    const QStringList keys = m_settings->childKeys();
    m_settings->endGroup();
    return keys;
}

QVariantList Sys::sqlite(const QString &path, const QString &sql) const
{
    QVariantList rows;
    if (!QFileInfo::exists(path)) {
        return rows;
    }
    const QString name = QStringLiteral("sys-%1").arg(quintptr(this));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
        db.setDatabaseName(path);
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=500");
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(sql)) {
                while (q.next()) {
                    QVariantMap row;
                    const QSqlRecord rec = q.record();
                    for (int i = 0; i < rec.count(); ++i) {
                        row.insert(rec.fieldName(i), q.value(i));
                    }
                    rows << row;
                }
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return rows;
}
