#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// The Store as QML sees it. Everything goes through the platform runtime's
// command line (wild-apps --json, docs/platform.md): the catalogue is the
// signed indexes it has checked, installs and removals are its jobs, run
// one at a time. Apps are described by app(id); every change bumps
// revision so bindings that call app() read it again.
class Store : public QObject
{
    Q_OBJECT
    // loading: no catalogue yet; ready; offline: no catalogue and no
    // connection; error: no catalogue for another reason (message says why).
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QVariantMap featured READ featured NOTIFY changed)
    // Lists are app ids, and change only when their contents do (not on
    // every progress tick), so views keep their place.
    Q_PROPERTY(QStringList picks READ picks NOTIFY listsChanged)
    Q_PROPERTY(QStringList updates READ updates NOTIFY listsChanged)
    Q_PROPERTY(QStringList installed READ installed NOTIFY listsChanged)
    Q_PROPERTY(int catalogRevision READ catalogRevision NOTIFY listsChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY changed)
    Q_PROPERTY(bool updatesChecked READ updatesChecked NOTIFY changed)
    Q_PROPERTY(QVariantMap allJob READ allJob NOTIFY changed)
    Q_PROPERTY(QString allError READ allError NOTIFY changed)

public:
    explicit Store(QObject *parent = nullptr);
    ~Store() override;

    QString status() const { return m_status; }
    QString message() const { return m_message; }
    bool online() const { return m_online; }
    bool refreshing() const { return m_refreshing; }
    int revision() const { return m_revision; }
    QVariantMap featured() const;
    QStringList picks() const;
    QStringList updates() const;
    QStringList installed() const;
    int catalogRevision() const { return m_catalogRevision; }
    int updateCount() const { return int(updates().size()); }
    bool updatesChecked() const { return m_updatesChecked; }
    QVariantMap allJob() const { return m_jobs.value("all").toMap(); }
    QString allError() const { return m_errors.value("all"); }

    Q_INVOKABLE QVariantMap app(const QString &id) const;
    Q_INVOKABLE QStringList search(const QString &query) const;
    // Every app the Store lists, the curated ones first, then by name.
    Q_INVOKABLE QStringList browse() const;
    // Kept for the app page; everything an app page shows is in the index.
    Q_INVOKABLE void loadDetails(const QString &) {}
    Q_INVOKABLE void install(const QString &id);
    Q_INVOKABLE void update(const QString &id);
    Q_INVOKABLE void uninstall(const QString &id);
    Q_INVOKABLE void updateAll();
    Q_INVOKABLE void cancel(const QString &id);
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void clearError(const QString &id);

signals:
    void changed();
    void listsChanged();
    void failed(const QString &id, const QString &message);

private:
    struct Job
    {
        QString id;
        QString kind; // install, update, uninstall
        QString key;  // app id, or "all" for Update all
    };

    void loadCatalogue();
    void loadInstalled();
    void enqueue(const Job &job);
    void startNext();
    void finishJob(bool ok, const QString &error);
    void setOnline(bool online);
    void bump();
    QVariantMap describe(const QString &id) const;
    QStringList sortedByName(const QStringList &ids) const;
    static QByteArray runQuiet(const QStringList &args, bool *ok = nullptr);

    QString m_status = "loading";
    QString m_message;
    bool m_online = true;
    bool m_refreshing = false;
    bool m_updatesChecked = false;
    int m_revision = 0;
    int m_catalogRevision = 0;

    QHash<QString, QJsonObject> m_catalog;
    QStringList m_featured;
    QStringList m_picks;
    QHash<QString, QJsonObject> m_installed;
    QVariantMap m_jobs; // app id (or "all") -> {kind, progress, queued}
    QHash<QString, QString> m_errors;
    QList<Job> m_queue;
    QProcess *m_running = nullptr;
    Job m_current;
    QProcess *m_refresher = nullptr;
};
