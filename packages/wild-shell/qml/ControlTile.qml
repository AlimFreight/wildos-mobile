import QtQuick
import WildShell
import WildShell.Backend
import "tiles.js" as Tiles

// One tile of the pull-down (Controls and Shade boards): a wide rounded
// rectangle (14 corners) in rgba(28,31,37,0.8) that never changes, with an
// icon square, the name and a state line ("Home", "Off", "In use"). Only
// the icon square shows the state: #2a2e36 off, the accent with a dark
// icon on, amber while the camera, microphone or location is in use. 64
// high in the first pull with a 46 square (compact 0), 60 with a 44 square
// in the expanded view (compact 1). A tile the phone cannot act on (no
// hardware or service) is dimmed and does nothing. Holding a tile opens
// its page in Settings, as on Android (settingsPage).
Item {
    id: tile
    property string tileId
    // Edit mode draws the tile off and inert (EditControls board).
    property bool editing: false
    // 0 first pull, 1 expanded; in between while the card opens.
    property real compact: 0
    signal settingsRequested(string page, point origin)
    // The Settings page a long press opens; "" for a tile with none.
    readonly property string settingsPage: ({
        wifi: "wifi-list", bluetooth: "bluetooth", hotspot: "hotspot", data: "mobile", airplane: "wifi",
        quiet: "modes", camera: "privacy", mic: "privacy", location: "location",
        rotate: "display", night: "display", saver: "saver"
    })[tileId] || ""

    height: Theme.u(64 - 4 * compact)

    readonly property bool privacy: Tiles.privacy(tileId)
    // A tap shows the new state at once, as Android does, and holds it until
    // the system reports it (Wi-Fi and Bluetooth take a second or two, and
    // a stale update on the way could flip the tile back): -1 none, 0 off, 1 on.
    property int optimistic: -1
    readonly property bool on: !editing && sys[1] && (optimistic >= 0 ? optimistic === 1 : sys[0])
    onSysChanged: if (optimistic >= 0 && (sys[0] ? 1 : 0) === optimistic) optimistic = -1
    Timer { id: settle; interval: 3000; onTriggered: tile.optimistic = -1 }
    readonly property bool available: editing || sys[1]
    // Something is using the camera, microphone or location right now.
    readonly property bool inUse: tileId === "camera" ? System.cameraInUse
        : tileId === "mic" ? System.microphoneInUse
        : tileId === "location" ? System.locationInUse : false
    readonly property string stateText: {
        if (!on) return qsTr("Off")
        if (privacy && inUse) return qsTr("In use")
        if (tileId === "wifi" && System.wifiName !== "") return System.wifiName
        if (tileId === "rotate") return qsTr("Auto")
        return qsTr("On")
    }
    // [on, available] from the system for each tile.
    readonly property var sys: {
        switch (tileId) {
        case "wifi": return [System.hasWifi && System.wifiEnabled, System.hasWifi]
        case "bluetooth": return [System.bluetoothEnabled, System.hasBluetooth]
        case "quiet": return [System.doNotDisturb, true]
        case "torch": return [System.torch, System.hasTorch]
        case "camera": return [System.cameraAllowed, true]
        case "mic": return [System.microphoneAllowed, true]
        case "location": return [System.locationAllowed, true]
        case "hotspot": return [System.hotspot, System.hasWifi]
        case "data": return [QuickSettings.mobileData, QuickSettings.hasMobileData]
        case "rotate": return [!System.rotationLocked, true]
        case "airplane": return [QuickSettings.airplane, QuickSettings.hasAirplane]
        case "saver": return [QuickSettings.powerSaver, QuickSettings.hasPowerSaver]
        // The shell's own Night Light (a colour matrix in the compositor);
        // GNOME's has no gamma to change on this panel.
        case "night": return [Style.nightOn, true]
        case "record": return [ScreenRecorder.recording, ScreenRecorder.available]
        // Casting and code scanning have nothing behind them on the phone yet.
        default: return [false, false]
        }
    }

    function toggle() {
        switch (tileId) {
        case "wifi": System.wifiEnabled = !System.wifiEnabled; break
        case "bluetooth": System.bluetoothEnabled = !System.bluetoothEnabled; break
        case "quiet": System.doNotDisturb = !System.doNotDisturb; break
        case "torch": System.torch = !System.torch; break
        case "camera": System.cameraAllowed = !System.cameraAllowed; break
        case "mic": System.microphoneAllowed = !System.microphoneAllowed; break
        case "location": System.locationAllowed = !System.locationAllowed; break
        case "hotspot": System.hotspot = !System.hotspot; break
        case "data": QuickSettings.mobileData = !QuickSettings.mobileData; break
        case "rotate": System.rotationLocked = !System.rotationLocked; break
        case "airplane": QuickSettings.airplane = !QuickSettings.airplane; break
        case "saver": QuickSettings.powerSaver = !QuickSettings.powerSaver; break
        case "night": Style.toggleNight(); break
        case "record":
            if (ScreenRecorder.recording) ScreenRecorder.stop()
            else ScreenRecorder.requestStart()
            break
        }
    }

    opacity: available ? 1 : 0.4

    // P3: in to 0.95 under the finger. The toggle haptic plays as a tap
    // changes it (H2).
    PressScale { id: press; pressed: tap.pressed }
    property bool tapped: false
    onOnChanged: if (tapped) {
        tapped = false
        Haptics.toggle()
    }

    Item {
        id: body
        anchors.fill: parent
        scale: press.value

        Rectangle {
            anchors.fill: parent
            radius: Theme.u(14)
            color: Theme.panelTile
        }

        Rectangle {
            id: square
            x: Theme.u(9 - tile.compact)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(46 - 2 * tile.compact)
            height: width
            radius: Theme.u(12)
            color: !tile.on ? Theme.tileOff : tile.privacy && tile.inUse ? "#ffcf7a" : Theme.accent
            Behavior on color { ColorAnimation { duration: Motion.effectsFastMs; easing.type: Motion.effectsEasing } }
            Glyph {
                anchors.centerIn: parent
                path: Tiles.glyph(tile.tileId)
                size: Theme.u(22)
                color: !tile.on ? Theme.textPrimary : tile.privacy && tile.inUse ? "#2a1a00" : "#13161b"
            }
        }
        Column {
            anchors.left: square.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(8)
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: Tiles.label(tile.tileId)
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
                font.weight: Theme.weight(Font.DemiBold)
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: tile.stateText
                color: Theme.textPrimary
                opacity: 0.7
                font.family: Theme.fontUi
                font.weight: Theme.weight(Font.Normal)
                font.pixelSize: Theme.u(13)
            }
        }
    }

    TapHandler {
        id: tap
        enabled: !tile.editing && tile.available
        // Android's long press (400 ms), the home bar's hold. Qt's own
        // default is the desktop's 800 ms, which felt like the phone
        // had missed the press.
        longPressThreshold: Theme.holdMs / 1000
        onTapped: {
            tile.tapped = true
            tile.optimistic = tile.on ? 0 : 1
            settle.restart()
            tile.toggle()
            // The system may answer a moment later (Wi-Fi, Bluetooth).
            tapWindow.restart()
        }
        onLongPressed: if (tile.settingsPage !== "") {
            Haptics.lift()
            tile.settingsRequested(tile.settingsPage, tile.mapToItem(null, tile.width / 2, tile.height / 2))
        }
    }
    Timer { id: tapWindow; interval: 600; onTriggered: tile.tapped = false }
}
