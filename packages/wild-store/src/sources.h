#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// The Store's Sources (Store Settings board): the repositories on this
// phone, and adding and removing the person's own, all through
// wild-apps repo (docs/custom-repos.md). Adding is two steps, as the page
// is: check fetches the site's description and verifies its catalogue
// against the root key it names, so the page can show that key's
// fingerprint; add then pins exactly that key.
class Sources : public QObject
{
    Q_OBJECT
    // One map per repository: name, title, url, channel, official,
    // userAdded, fingerprints, appCount (when its catalogue is here),
    // installed (ids of the apps on the phone that came from it).
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    // What check found: title, name, url, channel, fingerprints, appCount.
    Q_PROPERTY(QVariantMap found READ found NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)

public:
    explicit Sources(QObject *parent = nullptr);
    ~Sources() override;

    QVariantList list() const { return m_list; }
    bool busy() const { return m_process != nullptr; }
    QVariantMap found() const { return m_found; }
    QString error() const { return m_error; }

    // Read when the settings page opens, not at start, so the Store opens
    // no slower for it.
    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap source(const QString &name) const;
    Q_INVOKABLE void check(const QString &address);
    Q_INVOKABLE void add();
    Q_INVOKABLE void remove(const QString &name);
    // Forgets what check found, for a fresh Add source page.
    Q_INVOKABLE void clear();

signals:
    void listChanged();
    void stateChanged();
    void added(const QString &name);
    void removed(const QString &name);

private:
    void start(const QStringList &args, const QString &kind);

    QVariantList m_list;
    QVariantMap m_found;
    QString m_error;
    QProcess *m_process = nullptr;
};
