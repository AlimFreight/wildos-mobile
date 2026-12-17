import QtQuick
import Wild.Ui
import WildSettings.Backend

// Connected devices: Bluetooth (BlueZ) and USB. Paired devices connect and
// disconnect from here; Pair new device searches. USB shows what the port
// can do on this hardware.
Page {
    id: page
    title: qsTr("Connected devices")

    Component.onCompleted: Bluetooth.refresh()

    readonly property var paired: Bluetooth.devices.filter(d => d.paired)
    // A USB device controller is what lets the phone be a USB device
    // (file transfer, tethering); without one the port only charges.
    readonly property var udc: Sys.listDir("/sys/class/udc")
    property string usbFunctions: ""
    function readUsb() {
        if (udc.length === 0) return
        Sys.start("sh", ["-c", "for g in /sys/kernel/config/usb_gadget/*; do [ \"$(cat $g/UDC 2>/dev/null)\" ] && ls $g/configs/*/ 2>/dev/null; done"], r => {
            const f = r.out.split("\n").filter(l => /^(rndis|ecm|ncm|mass_storage|acm|ffs|mtp)/.test(l))
            // In words, once each: the bridge offers two serial ports and a
            // network link, which read as "acm, acm, ncm".
            const words = { acm: qsTr("a serial console"), ncm: qsTr("a network link"),
                            ecm: qsTr("a network link"), rndis: qsTr("a network link"),
                            mass_storage: qsTr("a drive"), mtp: qsTr("file transfer"),
                            ffs: qsTr("file transfer") }
            const said = []
            for (const n of f) {
                const w = words[n.split(".")[0]]
                if (w && said.indexOf(w) < 0) said.push(w)
            }
            page.usbFunctions = said.length > 1
                ? qsTr("%1 and %2").arg(said.slice(0, -1).join(", ")).arg(said[said.length - 1])
                : said.join("")
        })
    }
    Component.onDestruction: Bluetooth.stopDiscovery()

    function deviceGlyph(d) { return "bluetooth" }
    function stateText(d) {
        if (Bluetooth.busy === d.path) return qsTr("Connecting")
        if (d.connected) return d.battery >= 0 ? qsTr("Connected, battery %1%").arg(d.battery) : qsTr("Connected")
        return d.kind.length > 0 ? d.kind : qsTr("Not connected")
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "bluetooth-switch"
            glyph: "bluetooth"
            title: qsTr("Bluetooth")
            subtitle: !Bluetooth.available ? qsTr("This phone has no Bluetooth hardware")
                    : Bluetooth.powered ? qsTr("Visible as %1 while Pair new device is open").arg(Bluetooth.adapterName)
                    : qsTr("Off")
            enabled: Bluetooth.available
            checked: Bluetooth.powered
            onToggled: (on) => Bluetooth.setPowered(on)
        }
        GlyphRow {
            objectName: "bluetooth-pair"
            visible: Bluetooth.available
            icon: "plus"
            title: qsTr("Pair new device")
            enabled: Bluetooth.powered
            onClicked: page.pageStack.push(Qt.resolvedUrl("BluetoothPairPage.qml"))
        }
    }

    Note {
        visible: Bluetooth.error.length > 0
        text: Bluetooth.error
        color: Theme.privacyOn
    }

    Heading {
        visible: page.paired.length > 0
        text: qsTr("Saved devices")
    }

    Group {
        visible: page.paired.length > 0
        Repeater {
            model: page.paired
            delegate: GlyphRow {
                required property var modelData
                glyph: "bluetooth"
                title: modelData.name
                subtitle: page.stateText(modelData)
                onClicked: page.pageStack.push(Qt.resolvedUrl("BluetoothDevicePage.qml"), { path: modelData.path })
            }
        }
    }

    Heading {
        visible: Device.hasNfc
        text: qsTr("NFC")
    }

    Group {
        visible: Device.hasNfc
        SwitchRow {
            objectName: "nfc-switch"
            glyph: "nfc"
            title: qsTr("NFC")
            subtitle: Device.nfcOn ? qsTr("On") : qsTr("Off")
            checked: Device.nfcOn
            onToggled: (on) => Device.setNfcOn(on)
        }
    }

    Heading { text: qsTr("USB") }

    Group {
        GlyphRow {
            objectName: "usb-row"
            icon: "usb"
            title: page.udc.length === 0 ? qsTr("Charging only") : page.usbFunctions.length > 0 ? qsTr("USB connection") : qsTr("Charging only")
            subtitle: page.udc.length === 0
                ? qsTr("This phone's USB port charges it. It cannot act as a USB device on this hardware.")
                : page.usbFunctions.length > 0 ? qsTr("Offering %1 to a connected computer").arg(page.usbFunctions)
                : qsTr("No USB function is set up, so a computer only charges the phone.")
            chevron: false
            interactive: false
            Component.onCompleted: page.readUsb()
        }
    }

    Note {
        text: Protection.usbLockAvailable
            ? qsTr("While the phone is locked, new USB devices are blocked. Change this in Privacy and security.")
            : qsTr("A drive plugged into the phone shows in Backup and transfer.")
    }
}
