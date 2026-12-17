import QtQuick
import Wild.Ui
import WildChat.Backend

// A build without Telegram API credentials (README.md) cannot sign in to
// anything. Say so plainly instead of failing at the first request.
Item {
    id: page
    property var app
    property Item pageStack

    Rectangle { anchors.fill: parent; color: Theme.bgApp }

    Column {
        x: Theme.u(22)
        y: Theme.topInset + Theme.u(48)
        width: parent.width - 2 * x
        spacing: Theme.u(14)

        Image {
            width: Theme.u(72)
            height: width
            source: "qrc:/qt/qml/WildChat/icon.svg"
            sourceSize.width: width * 2
            sourceSize.height: height * 2
            opacity: 0.5
        }
        Gap { size: 6 }
        Label {
            width: parent.width
            text: qsTr("Not set up yet")
            size: 34
            weight: 600
            tracking: -0.015
            Accessible.role: Accessible.Heading
        }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("This copy of %1 was built without its Telegram API key, so it cannot connect to Telegram or sign you in.").arg(App.name)
            size: 17
            color: Theme.textSecondary
        }
        Gap { size: 4 }
        Banner {
            width: parent.width
            tone: "info"
            title: qsTr("Nothing has left this phone")
            body: qsTr("Without the key the app makes no connection at all. An update from Wild OS with the key fixes it; nothing on the phone needs changing.")
        }
        Gap { size: 4 }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("%1 %2, an unofficial app that uses the Telegram API.").arg(App.name).arg(App.version)
            size: 13
            color: Theme.textSecondary
        }
    }
}
