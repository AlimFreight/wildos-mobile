import QtQuick
import WildShell
import WildShell.Backend

// The permission prompt ("Permission prompt" board): a sheet over the app
// that asked, with the app's icon under a shield, what it wants, and three
// answers. Requests come from Permissions (xdg-desktop-portal's Access
// backend, or Wild OS's own Permissions API) and are answered one at a time.
Item {
    id: prompt
    readonly property bool shown: Permissions.pending
    // Stays mapped while the sheet slides away.
    readonly property bool needed: shown || unmapTimer.running
    onShownChanged: if (!shown) unmapTimer.restart()
    Timer { id: unmapTimer; interval: Theme.moveMs }

    readonly property string appName: {
        const n = Apps.name(Permissions.appId)
        return n !== "" ? n : "An app"
    }
    readonly property string what: Permissions.resource === "camera" ? "your camera"
        : Permissions.resource === "microphone" ? "your microphone"
        : Permissions.resource === "location" ? "your location" : ""
    readonly property bool vpn: Permissions.resource === "vpn"
    readonly property string title: vpn ? appName + " wants to set up a VPN"
        : what !== "" ? appName + " wants to use " + what
        : Permissions.fallbackTitle !== "" ? Permissions.fallbackTitle : appName + " wants access"
    // What saying yes means, before the app's own reason.
    readonly property string consequence: vpn ? "It can route all your internet traffic." : ""

    function reply(choice) {
        Permissions.answer(choice)
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.62)
        opacity: prompt.shown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        // The question needs an answer; taps outside the sheet do nothing.
        TapHandler {}
    }

    Item {
        id: sheet
        x: Theme.u(10)
        width: parent.width - Theme.u(20)
        height: column.height + Theme.u(26 + 16)
        y: prompt.shown ? parent.height - height - Theme.u(10) : parent.height + Theme.u(40)
        Behavior on y { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtPanel.spring; damping: Motion.qtPanel.damping; epsilon: 0.25 } }

        Card {
            anchors.fill: parent
            radius: Theme.radiusCard
        }

        Column {
            id: column
            x: Theme.u(20)
            y: Theme.u(26)
            width: parent.width - Theme.u(40)
            spacing: Theme.u(12)

            // The app's icon with the privacy shield on its corner.
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(64)
                height: Theme.u(64)
                AppIcon {
                    anchors.fill: parent
                    size: Theme.u(64)
                    shadow: false
                    source: Apps.icon(Permissions.appId)
                }
                Rectangle {
                    x: parent.width + Theme.u(8) - width
                    y: parent.height + Theme.u(6) - height
                    width: Theme.u(30)
                    height: width
                    radius: width / 2
                    color: Theme.dialog
                    Glyph {
                        anchors.centerIn: parent
                        size: Theme.u(22)
                        filled: true
                        color: Theme.shield
                        path: Glyphs.shield
                    }
                    // A tick on the shield; for a VPN, a keyhole: the shield
                    // with a key.
                    Glyph {
                        anchors.centerIn: parent
                        size: Theme.u(22)
                        color: Theme.accentInk
                        path: prompt.vpn ? "M12 8.6a2 2 0 1 0 0 4a2 2 0 1 0 0 -4zM12 12.6v3.4"
                                         : "M8.5 12l2.5 2.5 4.5-4.5"
                    }
                }
            }

            Text {
                width: parent.width
                topPadding: Theme.u(6)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: prompt.title
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(22)
                font.weight: Theme.weight(Font.DemiBold)
                font.letterSpacing: -0.01 * Theme.u(21)
                lineHeight: Theme.u(27)
                lineHeightMode: Text.FixedHeight
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: (prompt.consequence !== "" ? prompt.consequence + " " : "")
                      + (Permissions.reason !== "" ? Permissions.reason + " " : "")
                      + "You can change this any time in Privacy and security."
                color: Theme.dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.78) : Theme.ink(0.78)
                font.family: Theme.fontUi
                font.weight: Theme.weight(Font.Normal)
                font.pixelSize: Theme.u(15)
                lineHeight: Theme.u(21)
                lineHeightMode: Text.FixedHeight
            }

            Column {
                width: parent.width
                topPadding: Theme.u(8)
                spacing: Theme.u(10)

                Item {
                    width: parent.width
                    height: Theme.u(56)
                    scale: onceTap.pressed ? 0.97 : 1
                    Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
                    AccentFill { anchors.fill: parent; radius: Theme.radiusControl }
                    Text {
                        anchors.centerIn: parent
                        text: "Allow once"
                        color: Theme.accentInk
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(17)
                        font.weight: Theme.weight(Font.Bold)
                    }
                    TapHandler { id: onceTap; onTapped: prompt.reply("once") }
                }

                Rectangle {
                    width: parent.width
                    height: Theme.u(56)
                    radius: Theme.radiusControl
                    color: whileTap.pressed ? Theme.controlPressed : Theme.controlFill
                    Text {
                        anchors.centerIn: parent
                        text: "Allow while using the app"
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(17)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                    TapHandler { id: whileTap; onTapped: prompt.reply("while-using") }
                }

                Item {
                    width: parent.width
                    height: Theme.u(52)
                    opacity: blockTap.pressed ? 0.6 : 1
                    Text {
                        anchors.centerIn: parent
                        text: "Keep blocked"
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(17)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                    TapHandler { id: blockTap; onTapped: prompt.reply("deny") }
                }
            }

            Item {
                width: parent.width
                height: Theme.u(4 + 5)
                HomeIndicator {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                }
            }
        }
    }
}
