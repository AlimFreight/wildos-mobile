import QtQuick
import Wild.Ui
import Zignal

// Linking to an existing Signal account: a QR code for the phone that has
// Signal to scan. That phone stays the main device.
Page {
    id: page
    property var app
    title: qsTr("Link to your phone")
    headerStyle: "title"

    onBack: Signal.restart()

    Component.onCompleted: Signal.command({ op: "link", deviceName: qsTr("Wild OS phone") })

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        size: 15
        color: Theme.textSecondary
        text: qsTr("On the phone you use Signal on, open Signal, go to Settings, Linked devices, Link new device, and scan this code.")
    }
    Gap { size: 24 }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(280)
        height: width
        radius: Theme.u(Theme.radiusCard)
        color: Signal.linkUrl.length > 0 ? "#ffffff" : Theme.surface1
        border.color: Theme.border
        border.width: 1
        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("Linking code")

        Image {
            anchors.fill: parent
            anchors.margins: Theme.u(14)
            visible: Signal.linkUrl.length > 0
            source: Signal.linkUrl.length > 0 ? Shell.qrCode(Signal.linkUrl) : ""
            sourceSize.width: width
            sourceSize.height: height
            smooth: false
        }
        Column {
            anchors.centerIn: parent
            visible: Signal.linkUrl.length === 0
            spacing: Theme.u(10)
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Signal.state === "ready" ? qsTr("Linked") : qsTr("Asking Signal for a code")
                size: 15
                color: Theme.textSecondary
            }
        }
    }

    Gap { size: 20 }
    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        size: 13
        color: Theme.textSecondary
        text: qsTr("Messages from before linking stay on your phone. New ones arrive on both.")
    }

    Gap { size: 16 }
    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: Signal.lastError.text !== undefined
        tone: "attention"
        title: Signal.lastError.kind === "no-internet" ? qsTr("No connection to Signal") : qsTr("Linking did not finish")
        body: qsTr("Go back and try again.")
    }
}
