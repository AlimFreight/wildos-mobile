import QtQuick
import Wild.Ui
import WildSettings.Backend

// Wi-Fi and internet, Android's Network and internet: Wi-Fi, the mobile
// network, hotspot and aeroplane mode. Wi-Fi is NetworkManager (the
// Network backend); mobile data is ModemManager through NetworkManager;
// aeroplane mode is gsd-rfkill's switch, the one the pull-down uses.
Page {
    id: page
    title: qsTr("Wi-Fi and internet")

    property bool hasModem: false
    property string modemSummary: qsTr("Checking")
    property bool airplane: false
    property bool hasAirplane: false
    property bool hotspotOn: false

    readonly property var rfkillCall: ["call", "--session", "--dest", "org.gnome.SettingsDaemon.Rfkill",
                                      "--object-path", "/org/gnome/SettingsDaemon/Rfkill", "--method"]

    function readAirplane() {
        Sys.start("gdbus", rfkillCall.concat(["org.freedesktop.DBus.Properties.GetAll", "org.gnome.SettingsDaemon.Rfkill"]), r => {
            page.hasAirplane = r.code === 0 && /'HasAirplaneMode': <true>/.test(r.out)
            page.airplane = r.code === 0 && /'AirplaneMode': <true>/.test(r.out)
        })
    }
    function setAirplane(on) {
        page.airplane = on
        Sys.start("gdbus", rfkillCall.concat(["org.freedesktop.DBus.Properties.Set", "org.gnome.SettingsDaemon.Rfkill",
                                              "AirplaneMode", on ? "<true>" : "<false>"]), () => readAirplane())
    }
    function readModem() {
        Sys.start("mmcli", ["-L", "-J"], r => {
            let list = []
            try { list = JSON.parse(r.out)["modem-list"] || [] } catch (e) {}
            page.hasModem = list.length > 0
            if (!page.hasModem) {
                page.modemSummary = qsTr("No SIM or modem")
                return
            }
            Sys.start("mmcli", ["-m", list[0], "-J"], m => {
                try {
                    const modem = JSON.parse(m.out).modem
                    const op = modem["3gpp"]["operator-name"]
                    const state = modem.generic.state
                    page.modemSummary = state === "connected" ? (op && op !== "--" ? op : qsTr("Connected"))
                                      : state === "locked" ? qsTr("SIM locked")
                                      : modem.generic.sim === "--" ? qsTr("No SIM")
                                      : op && op !== "--" ? qsTr("%1, data off").arg(op) : qsTr("Not connected")
                } catch (e) {
                    page.modemSummary = qsTr("Not connected")
                }
            })
        })
    }
    function readHotspot() {
        Sys.start("nmcli", ["-t", "-f", "NAME", "connection", "show", "--active"], r => {
            page.hotspotOn = r.out.split("\n").indexOf("Hotspot") >= 0
        })
    }
    function reload() { readAirplane(); readModem(); readHotspot() }
    Component.onCompleted: reload()
    onVisibleChanged: if (visible) reload()

    Gap { size: 16 }

    Group {
        ListRow {
            objectName: "internet-wifi"
            icon: Network.wifiEnabled ? "wifi" : "wifiOff"
            title: qsTr("Wi-Fi")
            subtitle: !Network.wifiAvailable ? qsTr("This phone has no Wi-Fi hardware")
                    : !Network.wifiEnabled ? qsTr("Off")
                    : Network.connectedSsid.length > 0 ? Network.connectedSsid : qsTr("Not connected")
            minHeight: 66
            onClicked: page.pageStack.push(Qt.resolvedUrl("WifiPage.qml"))
            Switch {
                checked: Network.wifiAvailable && Network.wifiEnabled
                enabled: Network.wifiAvailable
                onToggled: (c) => Network.setWifiEnabled(c)
            }
        }
        GlyphRow {
            objectName: "internet-mobile"
            glyph: "sim"
            title: qsTr("Mobile network")
            subtitle: page.modemSummary
            onClicked: page.pageStack.push(Qt.resolvedUrl("TreePage.qml"), { key: "sim" })
        }
        GlyphRow {
            objectName: "internet-hotspot"
            glyph: "hotspot"
            title: qsTr("Hotspot")
            subtitle: !Network.wifiAvailable ? qsTr("Needs Wi-Fi hardware")
                    : page.hotspotOn ? qsTr("On, sharing this phone's internet") : qsTr("Off")
            onClicked: page.pageStack.push(Qt.resolvedUrl("HotspotPage.qml"))
        }
    }

    Gap { size: 12 }

    Group {
        SwitchRow {
            objectName: "internet-airplane"
            glyph: "plane"
            title: qsTr("Aeroplane mode")
            subtitle: page.hasAirplane ? qsTr("Turns off Wi-Fi, mobile and Bluetooth") : qsTr("This phone has no radios to turn off")
            enabled: page.hasAirplane
            checked: page.airplane
            onToggled: (on) => page.setAirplane(on)
        }
    }

    Note {
        visible: Network.wiredConnected
        text: qsTr("Connected by cable too.")
    }
}
