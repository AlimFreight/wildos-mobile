// wild-file-picker: the platform's file picker. The runtime's broker starts
// it, outside the app's sandbox, when an app asks for a file or a folder
// (docs/platform.md, "Files at first use"). It shows only the person's own
// folders, and prints what they chose, one path a line; exit 1 means they
// chose nothing.
//
//   wild-file-picker --mode open|open-multiple|folder|save --app NAME
//                    [--title T] [--name SUGGESTED] [--suffixes jpg,png] [--offer-keep]
//
// With --offer-keep (folders) the person may keep access; then the first
// line is "#keep".

#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QVariantList>

#include <cstdio>

// The folder on show. Never above the person's home, never into hidden
// directories (other programs' state).
class Folder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool atHome READ atHome NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
public:
    Folder(const QStringList &suffixes, bool foldersOnly)
        : m_path(QDir::homePath()), m_suffixes(suffixes), m_foldersOnly(foldersOnly)
    {
    }

    QString path() const { return m_path; }
    bool atHome() const { return m_path == QDir::homePath(); }
    QString title() const { return atHome() ? tr("Your files") : QFileInfo(m_path).fileName(); }

    QVariantList entries() const
    {
        QVariantList dirs;
        QVariantList files;
        const QDir dir(m_path);
        for (const QFileInfo &fi : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable,
                                                     QDir::Name | QDir::IgnoreCase | QDir::DirsFirst)) {
            if (fi.fileName().startsWith('.') || fi.isSymLink()) {
                continue;
            }
            if (fi.isDir()) {
                dirs << QVariantMap{{"name", fi.fileName()}, {"dir", true}, {"path", fi.absoluteFilePath()},
                                    {"detail", tr("Folder")}};
            } else if (!m_foldersOnly && fi.isFile()
                       && (m_suffixes.isEmpty() || m_suffixes.contains(fi.suffix().toLower()))) {
                files << QVariantMap{{"name", fi.fileName()}, {"dir", false}, {"path", fi.absoluteFilePath()},
                                     {"detail", QString("%1, %2").arg(QLocale().formattedDataSize(fi.size()),
                                                                      QLocale().toString(fi.lastModified().date(), "d MMMM yyyy"))}};
            }
        }
        return dirs + files;
    }

    Q_INVOKABLE void enter(const QString &path)
    {
        const QString canonical = QFileInfo(path).canonicalFilePath();
        if (canonical.startsWith(QDir::homePath() + "/") && QFileInfo(canonical).isDir()) {
            m_path = canonical;
            emit changed();
        }
    }
    Q_INVOKABLE void up()
    {
        if (!atHome()) {
            m_path = QFileInfo(m_path).absolutePath();
            emit changed();
        }
    }
    Q_INVOKABLE void choose(const QStringList &paths)
    {
        for (const QString &p : paths) {
            std::printf("%s\n", p.toUtf8().constData());
        }
        std::fflush(stdout);
        QCoreApplication::exit(0);
    }
    Q_INVOKABLE void cancel() { QCoreApplication::exit(1); }
    Q_INVOKABLE bool exists(const QString &name) const { return QFileInfo::exists(m_path + "/" + name); }

signals:
    void changed();

private:
    QString m_path;
    QStringList m_suffixes;
    bool m_foldersOnly;
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("wild-file-picker");
    app.setDesktopFileName("org.wildos.FilePicker");

    QCommandLineParser args;
    const QCommandLineOption mode("mode", "open, open-multiple, folder or save.", "mode", "open");
    const QCommandLineOption appName("app", "The app asking.", "name");
    const QCommandLineOption title("title", "The app's title for the request.", "title");
    const QCommandLineOption name("name", "A suggested name when saving.", "name");
    const QCommandLineOption suffixes("suffixes", "File types to show, comma separated.", "list");
    const QCommandLineOption offerKeep("offer-keep", "Offer to keep access to the folder.");
    args.addOptions({mode, appName, title, name, suffixes, offerKeep});
    args.process(app);

    const QString m = args.value(mode);
    Folder folder(args.value(suffixes).toLower().split(',', Qt::SkipEmptyParts), m == u"folder");
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("folder", &folder);
    engine.rootContext()->setContextProperty("pickMode", m);
    engine.rootContext()->setContextProperty("pickApp", args.value(appName));
    engine.rootContext()->setContextProperty("pickTitle", args.value(title));
    engine.rootContext()->setContextProperty("pickName", args.value(name));
    engine.rootContext()->setContextProperty("offerKeep", args.isSet(offerKeep));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    engine.loadFromModule("WildFilePicker", "Picker");
    return app.exec();
}

#include "main.moc"
