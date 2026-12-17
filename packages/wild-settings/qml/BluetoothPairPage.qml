import QtQuick
import Wild.Ui
import WildSettings.Backend

// Pair new device: searches while open and lists what answers, named
// devices only. Pairing codes appear in a sheet to compare or type.
Page {
    id: page
    title: qsTr("Pair new device")

    Component.onCompleted: Bluetooth.startDiscovery()
    Component.onDestruction: {
        Bluetooth.stopDiscovery()
        Bluetooth.setDiscoverable(false)
    }

    // Visible to other devices while this page is open, as Connected devices
    // says. BlueZ stops after five minutes by itself; this renews it before.
    Timer {
        interval: 240000
        repeat: true
        triggeredOnStart: true
        running: Bluetooth.powered
        onTriggered: Bluetooth.setDiscoverable(true)
    }

    readonly property var found: Bluetooth.devices.filter(d => !d.paired)

    Gap { size: 16 }

    Group {
        visible: page.found.length > 0
        Repeater {
            model: page.found
            delegate: GlyphRow {
                required property var modelData
                glyph: "bluetooth"
                title: modelData.name
                subtitle: Bluetooth.busy === modelData.path ? qsTr("Pairing") : modelData.kind
                chevron: false
                enabled: Bluetooth.busy.length === 0
                onClicked: Bluetooth.pair(modelData.path)
            }
        }
    }

    Note {
        gap: page.found.length > 0 ? 12 : 4
        text: !Bluetooth.powered ? qsTr("Turn on Bluetooth to pair a device.")
            : Bluetooth.discovering ? qsTr("Looking for devices. Make sure the other device is in pairing mode and close by.")
            : qsTr("Not looking right now.")
    }

    Gap { size: 12 }

    Button {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: Bluetooth.powered && !Bluetooth.discovering
        text: qsTr("Look again")
        style: "secondary"
        size: "medium"
        onClicked: Bluetooth.startDiscovery()
    }

    Note {
        visible: Bluetooth.error.length > 0
        text: Bluetooth.error
        color: Theme.privacyOn
    }

    overlay: [
        Sheet {
            id: sheet
            open: Bluetooth.request.kind !== undefined
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Theme.u(400)
            dismissable: true
            onClosed: Bluetooth.answer(false)

            readonly property string kind: Bluetooth.request.kind || ""
            Label {
                width: parent.width
                text: qsTr("Pair with %1?").arg(Bluetooth.request.name || "")
                size: 22
                weight: 600
                wrapMode: Text.WordWrap
            }
            Label {
                width: parent.width
                text: sheet.kind === "confirm" ? qsTr("Check that %1 shows this code.").arg(Bluetooth.request.name || "")
                    : sheet.kind === "display" ? qsTr("Type this code on %1, then press Enter there.").arg(Bluetooth.request.name || "")
                    : sheet.kind === "pin" || sheet.kind === "passkey" ? qsTr("Type the code shown on %1, often 0000 or 1234.").arg(Bluetooth.request.name || "")
                    : qsTr("Let %1 connect to this phone?").arg(Bluetooth.request.name || "")
                size: 16
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Label {
                visible: (Bluetooth.request.code || "").length > 0
                text: Bluetooth.request.code || ""
                size: 40
                weight: 600
                tracking: 0.1
            }
            TextField {
                id: codeField
                visible: sheet.kind === "pin" || sheet.kind === "passkey"
                width: parent.width
                placeholder: qsTr("Code")
                inputMethodHints: sheet.kind === "passkey" ? Qt.ImhDigitsOnly : Qt.ImhNoPredictiveText
            }
            Button {
                width: parent.width
                visible: sheet.kind !== "display"
                text: qsTr("Pair")
                onClicked: Bluetooth.answer(true, codeField.text)
            }
            Button {
                width: parent.width
                text: sheet.kind === "display" ? qsTr("Done") : qsTr("Cancel")
                style: "secondary"
                onClicked: Bluetooth.answer(sheet.kind === "display", "")
            }
        }
    ]
}
