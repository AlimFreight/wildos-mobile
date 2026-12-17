#include "screenrecorder.h"

#include "appscope.h"
#include "notifications.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

#include <csignal>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcRecord, "wild.shell.record")

static const char *Program = "wild-screenrec";

ScreenRecorder::ScreenRecorder(NotificationModel *notifications, QObject *parent)
    : QObject(parent)
    , m_notifications(notifications)
{
    connect(m_notifications, &NotificationModel::ActionInvoked, this, [this](uint id, const QString &key) {
        const QString path = m_notices.take(id);
        if (!path.isEmpty() && key == QLatin1String("default")) {
            openInPhotos(path);
        }
    });
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_seconds = int(m_clock.elapsed() / 1000);
        emit secondsChanged();
    });
}

ScreenRecorder::~ScreenRecorder()
{
    if (m_process) {
        ::kill(pid_t(m_process->processId()), SIGINT);
        m_process->waitForFinished(3000);
    }
}

bool ScreenRecorder::available() const
{
    return !QStandardPaths::findExecutable(QString::fromLatin1(Program)).isEmpty();
}

void ScreenRecorder::start()
{
    if (m_process || !available()) {
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Screen recordings";
    QDir().mkpath(dir);
    m_path = dir + "/Screen recording " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss") + ".mp4";

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QByteArray out = m_process->readAll().right(400);
        m_process->deleteLater();
        m_process = nullptr;
        m_tick.stop();
        m_seconds = 0;
        emit secondsChanged();
        emit recordingChanged();
        const QFileInfo file(m_path);
        if (file.exists() && file.size() > 0) {
            qCInfo(lcRecord, "saved %s", qPrintable(m_path));
            // The shell's own notice, not Photos': naming Photos put its
            // icon on the card and banner as though Photos had something new.
            // The camera icon, as a recording; a tap plays it in Photos.
            const uint id = m_notifications->Notify(
                tr("Screen recorder"), 0, QStringLiteral("qrc:/qt/qml/WildShell/assets/icons/camera.svg"),
                tr("Screen recording saved"), tr("In Videos, Screen recordings: %1").arg(file.fileName()),
                {QStringLiteral("default"), tr("Open")}, {}, 8000);
            m_notices.insert(id, m_path);
            emit saved(m_path);
        } else {
            qCWarning(lcRecord, "wild-screenrec ended (%d, %d): %s", code, int(status), out.constData());
            emit failed(tr("The screen recording could not be saved."));
        }
    });
    // wild-screenrec takes frames through a GPU buffer and scales them on
    // the GPU. wf-recorder's copy through shared memory made the
    // compositor read every frame back itself: 147 ms a frame on the
    // Pixel 6, the screen down to a fifth of its speed while recording
    // (tests/phone/record-smooth.sh). Below the compositor's priority.
    m_process->setChildProcessModifier([] { ::nice(10); });
    m_process->start(QString::fromLatin1(Program), {m_path});
    if (!m_process->waitForStarted(2000)) {
        qCWarning(lcRecord, "wild-screenrec did not start");
        m_process->deleteLater();
        m_process = nullptr;
        emit failed(tr("Screen recording could not start."));
        return;
    }
    qCInfo(lcRecord, "recording to %s", qPrintable(m_path));
    m_clock.start();
    m_seconds = 0;
    m_tick.start();
    emit secondsChanged();
    emit recordingChanged();
}

void ScreenRecorder::openInPhotos(const QString &path)
{
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.wildos.Photos"))) {
        auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.wildos.Photos"), QStringLiteral("/org/wildos/Photos"),
                                                  QStringLiteral("org.wildos.Photos"), QStringLiteral("Show"));
        msg << path;
        bus.call(msg, QDBus::NoBlock);
        return;
    }
    AppScope::launch(QStringLiteral("org.wildos.Photos"), QStringLiteral("wild-photos"), {path});
}

void ScreenRecorder::stop()
{
    if (!m_process) {
        return;
    }
    // SIGINT lets wild-screenrec finish the MP4; killing it leaves no index.
    ::kill(pid_t(m_process->processId()), SIGINT);
}
