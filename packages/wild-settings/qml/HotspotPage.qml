import QtQuick
import Wild.Ui
import WildSettings.Backend

// Hotspot: shares this phone's internet over Wi-Fi with NetworkManager's
// "Hotspot" connection, the one the pull-down tile turns on.
Page {
    id: page
    title: qsTr("Hotspot")

    property bool on: false
    property bool exists: false
    property string ssid: ""
    property string password: ""
    property bool showPassword: false
    property string error: ""
    property bool busy: false

    function reload() {
        Sys.start("nmcli", ["-t", "-f", "NAME", "connection", "show", "--active"], r => {
            page.on = r.out.split("\n").indexOf("Hotspot") >= 0
        })
        Sys.start("nmcli", ["-s", "-g", "802-11-wireless.ssid,802-11-wireless-security.psk", "connection", "show", "Hotspot"], r => {
            page.exists = r.code === 0
            if (r.code !== 0) return
            const v = r.out.split("\n")
            page.ssid = v[0] || ""
            page.password = v[1] || ""
        })
    }
    Component.onCompleted: reload()

    function setOn(want) {
        page.busy = true
        page.error = ""
        const args = !want ? ["connection", "down", "Hotspot"]
                   : page.exists ? ["connection", "up", "Hotspot"]
                   : ["device", "wifi", "hotspot"]
        Sys.start("nmcli", args, r => {
            page.busy = false
            if (r.code !== 0) {
                page.error = want ? qsTr("The hotspot could not start. Some Wi-Fi chips cannot share and join a network at once.")
                                  : r.err.trim()
            }
            reload()
        })
    }
    // NetworkManager makes the Hotspot connection the first time it is
    // turned on; a name or password chosen before that makes it, off.
    function modify(key, value) {
        const change = () => Sys.start("nmcli", ["connection", "modify", "Hotspot", key, value], r => {
            if (r.code !== 0) page.error = r.err.trim()
            else if (page.on) Sys.start("nmcli", ["connection", "up", "Hotspot"], () => reload())
            reload()
        })
        if (page.exists) {
            change()
            return
        }
        Sys.start("nmcli", ["device", "wifi", "hotspot"], () =>
            Sys.start("nmcli", ["connection", "down", "Hotspot"], () => change()))
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "hotspot-switch"
            glyph: "hotspot"
            title: qsTr("Use hotspot")
            subtitle: !Network.wifiAvailable ? qsTr("This phone has no Wi-Fi hardware")
                    : page.on ? qsTr("Others can join %1").arg(page.ssid) : qsTr("Off")
            enabled: Network.wifiAvailable
            busy: page.busy
            checked: page.on
            onToggled: (v) => page.setOn(v)
        }
    }

    Note {
        visible: page.error.length > 0
        text: page.error
        color: Theme.privacyOn
    }

    Heading { text: qsTr("How others join") }

    Group {
        enabled: Network.wifiAvailable
        GlyphRow {
            glyph: "wifi"
            title: qsTr("Hotspot name")
            subtitle: page.ssid.length > 0 ? page.ssid : qsTr("Made when you first turn it on")
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                    title: qsTr("Hotspot name"), text: page.ssid, allowEmpty: false })
                p.saved.connect((v) => page.modify("802-11-wireless.ssid", v))
            }
        }
        ListRow {
            icon: "key"
            minHeight: 66
            title: qsTr("Hotspot password")
            subtitle: page.password.length === 0 ? qsTr("Made when you first turn it on")
                    : page.showPassword ? page.password : "•".repeat(Math.min(12, page.password.length))
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                    title: qsTr("Hotspot password"), text: page.password, allowEmpty: false,
                    note: qsTr("At least 8 characters."), hints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText })
                p.saved.connect((v) => { if (v.length >= 8) page.modify("802-11-wireless-security.psk", v) })
            }
            RoundButton {
                visible: page.password.length > 0
                icon: page.showPassword ? "eyeOff" : "key"
                size: 40
                onClicked: page.showPassword = !page.showPassword
            }
        }
    }

    Note { text: qsTr("Sharing uses your mobile data, or a cable connection. The password stays on this phone.") }
}
