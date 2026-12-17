import QtQuick
import QtPositioning
import Wild.Ui
import WildPhone.Backend

// Emergency SOS (five presses of the power button): five seconds to cancel,
// an alarm through them if chosen, then the call. Once it is placed, the
// emergency contacts get a text saying so, with where the phone is if
// chosen and a position comes within a minute.
Rectangle {
    id: sos
    color: Theme.bgApp
    visible: active

    property bool active: false
    property int secondsLeft: 5
    property var settings: ({})
    property bool texted: false
    signal cancelled()

    function start() {
        settings = Launcher.sosSettings()
        secondsLeft = 5
        texted = false
        active = true
        tick.start()
        if (settings.alarm) alarm.running = true
    }
    function stop() {
        tick.stop()
        alarm.running = false
        active = false
    }

    Timer {
        id: tick
        interval: 1000
        repeat: true
        onTriggered: {
            sos.secondsLeft--
            if (sos.secondsLeft > 0) return
            stop()
            alarm.running = false
            Calls.dial(sos.settings.number || "112")
            sos.active = false
            if (sos.settings.location) {
                position.active = true
                giveUp.start()
            } else {
                sos.sendTexts(null)
            }
        }
    }

    // The alarm: the alarm sound again and again, on the alarm stream so
    // silent mode does not hush it.
    Item {
        id: alarm
        property bool running: false
        onRunningChanged: if (running) Platform.playAlarm(); else Platform.stopAlarm()
    }

    PositionSource {
        id: position
        active: false
        updateInterval: 1000
        onPositionChanged: {
            if (!position.position.latitudeValid || !position.position.longitudeValid) return
            active = false
            giveUp.stop()
            sos.sendTexts(position.position.coordinate)
        }
    }
    // Without a fix in a minute, the text goes without a place.
    Timer {
        id: giveUp
        interval: 60000
        onTriggered: {
            position.active = false
            sos.sendTexts(null)
        }
    }

    function sendTexts(coordinate) {
        if (texted) return
        texted = true
        let text = qsTr("I have called emergency services from this phone (Emergency SOS).")
        if (coordinate)
            text += " " + qsTr("I am here: https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=17/%1/%2")
                    .arg(coordinate.latitude.toFixed(5)).arg(coordinate.longitude.toFixed(5))
        Launcher.textEmergencyContacts(text)
    }

    Column {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        spacing: Theme.u(16)

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Emergency SOS")
            font.pixelSize: Theme.u(24)
            font.weight: Theme.weight(600)
            color: Theme.textPrimary
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: sos.secondsLeft
            font.pixelSize: Theme.u(96)
            font.weight: Theme.weight(250)
            color: Theme.textDestructive
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Calling %1 in %n second(s)", "", sos.secondsLeft).arg(sos.settings.number || "112")
            font.pixelSize: Theme.u(17)
            color: Theme.textSecondary
        }
        Gap { size: 24 }
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Cancel")
            style: "light"
            onClicked: {
                sos.stop()
                sos.cancelled()
            }
        }
    }
}
