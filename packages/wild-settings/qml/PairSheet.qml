import QtQuick
import Wild.Ui
import WildSettings.Backend

// Pairing ("Phone · Pairing" board): opened by Pair with a computer, it
// waits for the computer to open pairing too, then shows the six-digit
// code both screens must agree on. Pair confirms this side; the pairing
// completes once the computer confirms as well.
Item {
    id: root
    readonly property string phase: Link.pairing.state || "idle"
    readonly property bool open: phase === "open" || phase === "code" || phase === "waiting" || phase === "failed"
    visible: open || scrim.opacity > 0

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#000000"
        opacity: root.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        TapHandler { enabled: root.open }
    }

    Sheet {
        id: sheet
        objectName: "pair-sheet"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(470) + Theme.bottomInset
        open: root.open
        spacing: 14
        onClosed: Link.stopPairing()

        Item { width: parent.width; height: Theme.u(6) }

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: Icons.desktop
            size: 72
            strokeWidth: 1.1
            color: Theme.textSecondary
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.phase === "open" ? qsTr("Looking for your computer")
                : root.phase === "failed" ? qsTr("Not paired")
                : Link.pairing.name || ""
            size: 22
            weight: 600
            wrapMode: Text.WordWrap
        }

        Item {
            width: parent.width
            height: Theme.u(56)
            Label {
                objectName: "pair-code"
                anchors.centerIn: parent
                visible: root.phase === "code" || root.phase === "waiting"
                text: Link.pairing.code || ""
                size: 34
                weight: 300
                tracking: 0.08
                font.features: { "tnum": 1 }
            }
            Spinner {
                anchors.centerIn: parent
                visible: root.phase === "open"
            }
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.phase === "open" ? qsTr("On the computer, open Settings, Phone and choose Pair. Keep both on the same Wi-Fi.")
                : root.phase === "code" ? qsTr("Same code on the computer?")
                : root.phase === "waiting" ? qsTr("Now confirm on the computer.")
                : Link.pairing.why || qsTr("The computer did not confirm in time.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }

        Button {
            objectName: "pair-confirm"
            width: parent.width
            visible: root.phase === "code" || root.phase === "waiting"
            text: qsTr("Pair")
            busy: root.phase === "waiting"
            enabled: root.phase === "code"
            onClicked: Link.confirmPairing()
        }
        Button {
            objectName: "pair-cancel"
            width: parent.width
            text: root.phase === "failed" ? qsTr("Close") : qsTr("Not now")
            style: "secondary"
            onClicked: Link.stopPairing()
        }
    }
}
