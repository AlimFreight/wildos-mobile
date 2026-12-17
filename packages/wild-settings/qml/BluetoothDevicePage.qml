import QtQuick
import Wild.Ui
import WildSettings.Backend

// One saved Bluetooth device: connect or disconnect, rename, forget.
Page {
    id: page
    property string path
    readonly property var device: Bluetooth.devices.find(d => d.path === path) || ({})
    title: device.name || qsTr("Device")

    property bool confirmForget: false

    Gap { size: 16 }

    Group {
        GlyphRow {
            glyph: "bluetooth"
            title: page.device.connected ? qsTr("Connected") : qsTr("Not connected")
            subtitle: [page.device.kind, page.device.battery >= 0 ? qsTr("battery %1%").arg(page.device.battery) : ""]
                      .filter(s => s && s.length > 0).join(", ")
            chevron: false
            interactive: false
        }
    }

    Gap { size: 16 }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(16)
        spacing: Theme.u(8)
        readonly property real tileWidth: (page.width - Theme.u(32) - 2 * spacing) / 3
        ActionTile {
            width: parent.tileWidth
            text: page.device.connected ? qsTr("Disconnect") : qsTr("Connect")
            icon: "link"
            enabled: Bluetooth.busy.length === 0
            onClicked: page.device.connected ? Bluetooth.disconnectDevice(page.path) : Bluetooth.connectDevice(page.path)
        }
        ActionTile {
            width: parent.tileWidth
            text: qsTr("Rename")
            icon: "text"
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                    title: qsTr("Rename"), text: page.device.name, allowEmpty: false })
                p.saved.connect((v) => Bluetooth.rename(page.path, v))
            }
        }
        ActionTile {
            width: parent.tileWidth
            text: qsTr("Forget")
            icon: "trash"
            destructive: true
            onClicked: page.confirmForget = true
        }
    }

    Note {
        gap: 16
        text: qsTr("Address %1").arg(page.device.address || "")
    }

    Note {
        visible: Bluetooth.error.length > 0
        text: Bluetooth.error
        color: Theme.privacyOn
    }

    overlay: [
        ConfirmSheet {
            open: page.confirmForget
            title: qsTr("Forget %1?").arg(page.device.name || "")
            body: qsTr("You will need to pair it again to use it with this phone.")
            confirmText: qsTr("Forget")
            onConfirmed: {
                page.confirmForget = false
                Bluetooth.forget(page.path)
                page.back()
            }
            onCancelled: page.confirmForget = false
        }
    ]
}
