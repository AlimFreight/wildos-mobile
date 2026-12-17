import QtQuick
import WildShell
import WildShell.Backend

// Settings > Accessibility > Interaction > Accessibility menu: a round
// button at the bottom right over everything, which opens a large grid of
// what the buttons and gestures do, for anyone who finds them hard.
Item {
    id: menu
    property var shell
    property bool open: false
    // Where the button sits, for the window's input region.
    readonly property rect buttonRect: Qt.rect(width - Theme.u(76), height - Theme.u(140), Theme.u(60), Theme.u(60))

    function act(what) {
        open = false
        Haptics.tick()
        switch (what) {
        case "back": WindowControl.sendBack(); break
        case "home": shell.goHome(); break
        case "recents": shell.showRecents(); break
        case "controls": shell.panel = "controls"; break
        case "notifications": shell.panel = "shade"; break
        case "lock": shell.lock(); Power.turnScreenOff(); break
        case "power": shell.buttons.openPowerMenu(); break
        case "screenshot": Qt.callLater(shell.buttons.takeScreenshot); break
        case "volup": System.volumeKey(1); break
        case "voldown": System.volumeKey(-1); break
        case "brightup": System.brightness = Math.min(100, System.brightness + 15); break
        case "brightdown": System.brightness = Math.max(5, System.brightness - 15); break
        }
    }

    readonly property var actions: [
        { key: "back", text: qsTr("Back"), path: "M15 5l-8 7 8 7" },
        { key: "home", text: qsTr("Home"), path: "M4 11l8-6.5 8 6.5V20h-5v-5h-6v5H4z" },
        { key: "recents", text: qsTr("Recent apps"), path: "M6 6h12v12H6z" },
        { key: "notifications", text: qsTr("Notifications"), path: "M18 8a6 6 0 0 0-12 0c0 7-3 9-3 9h18s-3-2-3-9M13.7 21a2 2 0 0 1-3.4 0" },
        { key: "controls", text: qsTr("Quick controls"), path: "M5 4h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1zM15 4h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1h-4a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1zM5 14h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1v-4a1 1 0 0 1 1-1zM15 14h4a1 1 0 0 1 1 1v4a1 1 0 0 1-1 1h-4a1 1 0 0 1-1-1v-4a1 1 0 0 1 1-1z" },
        { key: "screenshot", text: qsTr("Screenshot"), path: "M4 8V5a1 1 0 0 1 1-1h3M16 4h3a1 1 0 0 1 1 1v3M20 16v3a1 1 0 0 1-1 1h-3M8 20H5a1 1 0 0 1-1-1v-3" },
        { key: "voldown", text: qsTr("Volume down"), path: "M11 5L6 9H2v6h4l5 4zM15.5 12h5" },
        { key: "volup", text: qsTr("Volume up"), path: "M11 5L6 9H2v6h4l5 4zM15.5 12h5M18 9.5v5" },
        { key: "lock", text: qsTr("Lock screen"), path: "M6 11h12a2 2 0 0 1 2 2v7a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2v-7a2 2 0 0 1 2-2zM8 11V7a4 4 0 0 1 8 0v4" },
        { key: "brightdown", text: qsTr("Dimmer"), path: "M12 8a4 4 0 1 1 0 8a4 4 0 1 1 0-8z" },
        { key: "brightup", text: qsTr("Brighter"), path: "M12 8a4 4 0 1 1 0 8a4 4 0 1 1 0-8zM12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" },
        { key: "power", text: qsTr("Power"), path: "M12 3v9M6.3 6.8a8 8 0 1 0 11.4 0" }
    ]

    // The dim behind the open grid; a tap outside closes it.
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: menu.open ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        TapHandler { onTapped: menu.open = false }
    }

    Rectangle {
        id: panel
        visible: menu.open
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(40)
        width: parent.width - Theme.u(24)
        height: grid.height + Theme.u(32)
        radius: Theme.u(28)
        color: Theme.dark ? "#1c1f25" : "#ffffff"
        Grid {
            id: grid
            anchors.centerIn: parent
            columns: 3
            rowSpacing: Theme.u(8)
            columnSpacing: Theme.u(8)
            Repeater {
                model: menu.actions
                delegate: Rectangle {
                    id: cell
                    required property var modelData
                    width: (panel.width - Theme.u(32) - 2 * Theme.u(8)) / 3
                    height: Theme.u(96)
                    radius: Theme.u(18)
                    color: Theme.dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.05)
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.text
                    Column {
                        anchors.centerIn: parent
                        spacing: Theme.u(8)
                        Glyph {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: Theme.u(30)
                            color: Theme.textPrimary
                            path: cell.modelData.path
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: cell.modelData.text
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(14)
                            font.weight: Theme.weight(Font.Medium)
                        }
                    }
                    TapHandler { onTapped: menu.act(cell.modelData.key) }
                }
            }
        }
    }

    // The button that opens it.
    Rectangle {
        x: menu.buttonRect.x
        y: menu.buttonRect.y
        width: menu.buttonRect.width
        height: width
        radius: width / 2
        visible: !menu.open
        color: Theme.accent
        opacity: 0.92
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Accessibility menu")
        Glyph {
            anchors.centerIn: parent
            size: Theme.u(28)
            color: "#13161b"
            path: "M12 4a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0-3zM5 9l7 1.5L19 9M12 10.5V15M9 21l3-6 3 6"
        }
        TapHandler { onTapped: { Haptics.tick(); menu.open = true } }
    }
}
