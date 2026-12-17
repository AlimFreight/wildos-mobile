// wildos-nfc: NFC tags in the person's session. While the phone is unlocked
// with its screen on and NFC switched on in Settings, neard polls for tags;
// a tag with a link, a phone number, a Wi-Fi network, a contact or text
// gets a notification with the button that does the useful thing.

#include "dispatch.h"
#include "ndef.h"
#include "neard.h"
#include "session.h"

#include <QCoreApplication>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("wildos-nfc"));

    Session session;
    Neard neard;
    Dispatcher dispatcher(&session);

    QObject::connect(&session, &Session::changed, &neard, [&] { neard.setWanted(session.ready()); });
    neard.setWanted(session.ready());

    QObject::connect(&neard, &Neard::ndefReceived, &dispatcher,
                     [&](const QByteArray &ndef) { dispatcher.handle(ndef::interpret(ndef)); });
    QObject::connect(&neard, &Neard::wscReceived, &dispatcher, [&](const QByteArray &wsc) {
        ndef::Action a;
        a.wifi = ndef::wifiFromWsc(wsc);
        if (!a.wifi.ssid.isEmpty()) {
            a.kind = ndef::Kind::Wifi;
        }
        dispatcher.handle(a);
    });

    return app.exec();
}
