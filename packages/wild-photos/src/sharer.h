// What the share sheet does. Every route out of the app goes through
// prepare(), which hands over clean copies (no location, no camera details)
// unless the user has turned that off.
#pragma once

#include <QObject>
#include <QSettings>
#include <QVariantList>

class Sharer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool stripMetadata READ stripMetadata WRITE setStripMetadata NOTIFY stripMetadataChanged)
    Q_PROPERTY(QVariantList people READ people NOTIFY targetsChanged)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY targetsChanged)
public:
    explicit Sharer(bool demo, QObject *parent = nullptr);

    bool stripMetadata() const;
    void setStripMetadata(bool on);
    QVariantList people() const { return m_people; }
    QVariantList apps() const { return m_apps; }

    // Re-reads recent conversations and installed apps (when the sheet opens).
    Q_INVOKABLE void refresh();

    Q_INVOKABLE void sendTo(const QString &number, const QStringList &paths);
    Q_INVOKABLE void openIn(const QString &appId, const QStringList &paths);
    Q_INVOKABLE void copy(const QStringList &paths);
    Q_INVOKABLE void saveToFiles(const QStringList &paths);
    Q_INVOKABLE void print(const QStringList &paths);

signals:
    void stripMetadataChanged();
    void targetsChanged();
    // A short line for the toast, and whether the sheet should close.
    void finished(const QString &message, bool ok);

private:
    // Clean copies in a private folder under XDG_RUNTIME_DIR, or the
    // originals when stripping is off. Empty on failure (error filled).
    QStringList prepare(const QStringList &paths, QString *error);
    static void cleanOldCopies();

    bool m_demo = false;
    QSettings m_settings;
    QVariantList m_people;
    QVariantList m_apps;
};
