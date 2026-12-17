#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QVariantList>

// The recordings in ~/Recordings, newest first. Inside the sandbox ~ is the
// app's own data directory, so nothing else on the phone is in reach.
class Library : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList recordings READ recordings NOTIFY changed)
    Q_PROPERTY(QString nextName READ nextName NOTIFY changed)
public:
    QString dir() const { return QDir::home().filePath("Recordings"); }

    QVariantList recordings() const
    {
        QVariantList out;
        const QDate today = QDate::currentDate();
        for (const QFileInfo &fi : QDir(dir()).entryInfoList({"*.wav"}, QDir::Files, QDir::Time)) {
            const QDateTime t = fi.lastModified();
            QString when = t.date() == today ? tr("Today, %1").arg(t.toString("HH:mm"))
                         : t.date() == today.addDays(-1) ? tr("Yesterday")
                         : t.date().daysTo(today) < 7 ? QLocale().dayName(t.date().dayOfWeek())
                                                      : QLocale().toString(t.date(), "d MMMM");
            const int seconds = int(qMax<qint64>(0, fi.size() - 44) / 96000);
            out << QVariantMap{{"file", fi.absoluteFilePath()},
                               {"name", fi.completeBaseName()},
                               {"when", when},
                               {"length", QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'))}};
        }
        return out;
    }

    // "Recording 3", one more than the highest number used so far.
    QString nextName() const
    {
        int n = 0;
        for (const QFileInfo &fi : QDir(dir()).entryInfoList({"Recording *.wav"}, QDir::Files)) {
            n = qMax(n, fi.completeBaseName().section(' ', 1).toInt());
        }
        return QString("Recordings/Recording %1.wav").arg(n + 1);
    }

    Q_INVOKABLE void reload() { emit changed(); }
    Q_INVOKABLE void remove(const QString &file)
    {
        if (QFileInfo(file).absolutePath() == dir()) {
            QFile::remove(file);
        }
        emit changed();
    }

signals:
    void changed();
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Voice Memos");
    // The window's Wayland app id, so the shell knows which app it is.
    app.setDesktopFileName("org.wildos.VoiceMemos");
    QDir().mkpath(QDir::home().filePath("Recordings"));
    Library library;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("library", &library);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildVoiceMemos", "Main");
    return app.exec();
}

#include "main.moc"
