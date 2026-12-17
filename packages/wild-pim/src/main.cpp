// wild-pim: the phone's contacts and calendars (D101). A user service on the
// session bus, started with the session and by D-Bus activation.
#include "dav.h"
#include "db.h"
#include "reminders.h"
#include "service.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QThread>
#include <QTimer>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("wild-pim");

    if (!Db::open()) {
        qCritical("wild-pim: cannot open the store in %s", qPrintable(Db::dataDir()));
        return 1;
    }

    QThread syncThread;
    syncThread.setObjectName("sync");
    auto *sync = new Sync;
    sync->moveToThread(&syncThread);
    QObject::connect(&syncThread, &QThread::finished, sync, &QObject::deleteLater);
    syncThread.start(QThread::LowPriority);

    Service service(sync);
    new ContactsAdaptor(&service);
    new CalendarAdaptor(&service);
    new AccountsAdaptor(&service);
    new AppsAdaptor(&service);

    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject("/org/wildos/Pim", &service)) {
        qCritical("wild-pim: cannot register the object");
        return 1;
    }
    if (!bus.registerService("org.wildos.Pim")) {
        qCritical("wild-pim: org.wildos.Pim is already taken");
        return 1;
    }

    Reminders reminders;
    reminders.check();
    // The first sync waits for the session to settle and the network to come up.
    QTimer::singleShot(20000, sync, [sync] { QMetaObject::invokeMethod(sync, "syncAll", Qt::QueuedConnection); });

    const int rc = app.exec();
    syncThread.quit();
    syncThread.wait(5000);
    return rc;
}
