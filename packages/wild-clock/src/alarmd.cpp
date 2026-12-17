// wild-alarmd: wakes the phone for the next alarm or timer (schedule.h)
// and opens Clock's ringing screen when it is due.
//
// A CLOCK_REALTIME_ALARM timerfd fires even with the phone suspended and
// wakes it; that clock needs CAP_WAKE_ALARM, which wild-alarmd.service
// gives the phone's user for this program alone. It re-arms whenever
// alarms.json changes, and at every ring.

#include "schedule.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSocketNotifier>
#include <QTimer>

#include <sys/timerfd.h>
#include <unistd.h>

class Alarmd : public QObject
{
public:
    Alarmd()
    {
        m_fd = timerfd_create(CLOCK_REALTIME_ALARM, TFD_CLOEXEC | TFD_NONBLOCK);
        if (m_fd < 0) {
            // Without CAP_WAKE_ALARM: rings still come while the phone is
            // awake, which is better than none.
            qWarning("wild-alarmd: no wake alarm clock (%s); alarms will not wake a sleeping phone",
                     strerror(errno));
            m_fd = timerfd_create(CLOCK_REALTIME, TFD_CLOEXEC | TFD_NONBLOCK);
        }
        auto *n = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, &Alarmd::fired);

        const QString dir = QFileInfo(Schedule::path()).absolutePath();
        QDir().mkpath(dir);
        m_watch.addPath(dir);
        // Debounced: an edit is a write and a rename.
        m_debounce.setSingleShot(true);
        m_debounce.setInterval(200);
        connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
        connect(&m_debounce, &QTimer::timeout, this, &Alarmd::arm);
        arm();
    }

private:
    void arm()
    {
        const Schedule::Next n = Schedule::next(Schedule::load(), QDateTime::currentDateTime());
        m_what = n.what;
        itimerspec spec{};
        if (n.when.isValid()) {
            const qint64 ms = n.when.toMSecsSinceEpoch();
            spec.it_value.tv_sec = ms / 1000;
            spec.it_value.tv_nsec = (ms % 1000) * 1000000;
            qInfo("wild-alarmd: next is %s at %s", qPrintable(n.what), qPrintable(n.when.toString(Qt::ISODate)));
        }
        timerfd_settime(m_fd, TFD_TIMER_ABSTIME, &spec, nullptr);
        noteNextAlarm();
    }

    // The next alarm (not a timer) in seconds since 1970, or nothing, for
    // Adaptive charging (wild-adaptive-charge), which finishes charging
    // shortly before it.
    void noteNextAlarm()
    {
        QDateTime first;
        const QDateTime now = QDateTime::currentDateTime();
        for (const QJsonValue &v : Schedule::load().value("alarms").toArray()) {
            const QDateTime t = Schedule::nextFor(v.toObject(), now);
            if (t.isValid() && (!first.isValid() || t < first)) {
                first = t;
            }
        }
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/wildos";
        QDir().mkpath(dir);
        QSaveFile f(dir + "/next-alarm");
        if (f.open(QIODevice::WriteOnly)) {
            f.write(first.isValid() ? QByteArray::number(first.toSecsSinceEpoch()) + '\n' : QByteArray());
            f.commit();
        }
    }

    void fired()
    {
        uint64_t count = 0;
        [[maybe_unused]] auto r = ::read(m_fd, &count, sizeof count);
        const QString what = m_what;
        if (what.isEmpty()) {
            arm();
            return;
        }
        // What rang is done with: a timer and a snooze are cleared, an
        // alarm that rings once turns itself off.
        QJsonObject all = Schedule::load();
        if (what == u"timer") {
            all.remove("timer");
        } else {
            if (all.value("snooze").toObject().value("id").toString() == what) {
                all.remove("snooze");
            }
            QJsonArray alarms = all.value("alarms").toArray();
            for (int i = 0; i < alarms.size(); ++i) {
                QJsonObject a = alarms.at(i).toObject();
                if (a.value("id").toString() == what && a.value("days").toArray().isEmpty()) {
                    a["on"] = false;
                    alarms.replace(i, a);
                }
            }
            all["alarms"] = alarms;
        }
        Schedule::save(all);
        qInfo("wild-alarmd: ringing %s", qPrintable(what));
        QProcess::startDetached("systemd-run", {"--user", "--collect", "-q", "wild-clock", "--ring", what});
        arm();
    }

    int m_fd = -1;
    QString m_what;
    QFileSystemWatcher m_watch;
    QTimer m_debounce;
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName("wildos");
    Alarmd daemon;
    return app.exec();
}
