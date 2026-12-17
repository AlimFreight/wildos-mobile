import QtQuick
import WildShell
import WildShell.Backend

// All apps (Apps board): a search field under the title, then A to Z, with
// the small utilities gathered in a Tools group. Rises from the bottom;
// swipe down or go home to close. Press and hold an app for its menu.
Rectangle {
    id: all
    property bool shown: false
    signal launch(string appKey, point origin)
    signal closeRequested()

    // How far home's swipe up has pulled it (0 to 1), or -1.
    property real pull: -1

    // It follows the finger 1:1 while home pulls it up or a drag pulls it
    // down from the top of the list, and otherwise settles from wherever it
    // is: a Behavior on y would chase every finger move 560 ms behind.
    readonly property real goal: pull >= 0 ? height * (1 - pull) : shown ? down : height
    readonly property bool tracking: pull >= 0 || down > 0
    property real offset: height
    function place() {
        if (tracking) {
            settle.stop()
            offset = goal
        } else if (Math.abs(offset - goal) > 0.5) {
            settle.from = offset
            settle.to = goal
            settle.restart()
        }
    }
    onGoalChanged: place()
    onTrackingChanged: place()
    onHeightChanged: if (!settle.running && !tracking) offset = goal
    NumberAnimation {
        id: settle
        target: all
        property: "offset"
        duration: Theme.moveMs
        easing.type: Easing.Bezier
        easing.bezierCurve: Theme.curve
    }

    // Pulled down from the top of the list (or by the header), the whole
    // panel comes with the finger; let go far or fast enough, it closes.
    // Flickable moves half as far as the finger past its bounds, so twice
    // the grid's overshoot is the finger's distance.
    readonly property real gridDown: grid.draggingVertically ? Math.max(0, -2 * grid.verticalOvershoot) : 0
    readonly property real headerDown: headerDrag.active ? Math.max(0, headerDrag.translation.y) : 0
    readonly property real down: Math.max(gridDown, headerDown)
    property var downSamples: []
    property real lastDown: 0
    // Only while a finger is down: letting go also brings down back to 0.
    onDownChanged: {
        if (!grid.draggingVertically && !headerDrag.active) return
        const now = Date.now()
        lastDown = down
        downSamples = downSamples.filter(p => now - p.t < 100).concat([{ t: now, y: down }])
    }
    function downEnded() {
        const now = Date.now()
        const recent = downSamples.filter(p => now - p.t < 100)
        let v = 0
        if (recent.length > 1) v = (recent[recent.length - 1].y - recent[0].y) * 1000 / Math.max(40, now - recent[0].t)
        const dist = lastDown
        downSamples = []
        lastDown = 0
        if ((dist > Theme.u(80) || v > Theme.u(350)) && v > -Theme.u(300)) all.closeRequested()
    }

    color: Theme.bgApp
    visible: offset < height
    y: offset
    onShownChanged: {
        if (!shown) {
            search.text = ""
            folder.open = false
            menu.close()
        }
    }

    // Utilities that live in the Tools group, by their icon.
    readonly property var toolKeys: ["calculator", "clock", "files", "notes", "voice"]
    readonly property string query: search.text.trim().toLowerCase()

    readonly property var tools: {
        Apps.count
        return Apps.ids().filter(id => toolKeys.indexOf(Apps.iconKey(id)) >= 0)
    }
    // Grid entries: an app id, or "" for the Tools group, which sorts as
    // "Tools". A group of one is just the app.
    readonly property var entries: {
        Apps.count
        const ids = Apps.ids()
        if (query !== "") return ids.filter(id => Apps.name(id).toLowerCase().indexOf(query) >= 0)
        if (tools.length < 2) return ids
        const out = ids.filter(id => tools.indexOf(id) < 0)
        let at = out.findIndex(id => Apps.name(id).localeCompare("Tools") > 0)
        if (at < 0) at = out.length
        out.splice(at, 0, "")
        return out
    }

    // Home itself, which knows the dock and where a new app fits.
    property var home: null
    function isOnHome(id) {
        return !!home && home.isOnHome(id)
    }
    function addToHome(id) {
        if (home) home.addApp(id)
    }

    StatusBar {
        id: status
        anchors.left: parent.left
        anchors.right: parent.right
        ink: Theme.textPrimary
    }

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: Theme.u(58)
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        height: Theme.u(40)
        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: "All apps"
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(34)
            font.weight: Theme.weight(Font.DemiBold)
            font.letterSpacing: -0.015 * Theme.u(32)
        }
        Text {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(6)
            text: Apps.count + (Apps.count === 1 ? " app" : " apps")
            color: Theme.textPrimary
            opacity: 0.75
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(15)
        }
    }

    // Search, under the title (Apps board v3): 52pt, radius 14.
    Card {
        id: field
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(18)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: Theme.u(52)
        radius: Theme.radiusControl

        Glyph {
            id: glass
            anchors.left: parent.left
            anchors.leftMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            path: Glyphs.search
            size: Theme.u(22)
            }
        TextInput {
            id: search
            anchors.left: glass.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(17)
            // App names, not sentences: no capitals, no suggestions.
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            Text {
                // Stays until something is typed, focused or not, as on the board.
                visible: search.text === "" && search.preeditText === ""
                text: "Search apps"
                color: Theme.textSecondary
                font: search.font
            }
        }
    }

    Text {
        id: section
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(18)
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(22)
        text: all.query === "" ? "A to Z" : (all.entries.length === 0 ? "No apps match" : "Results")
        color: Theme.textPrimary
        opacity: 0.8
        font.family: Theme.fontUi
        font.pixelSize: Theme.u(15)
        font.weight: Theme.weight(Font.DemiBold)
    }

    GridView {
        id: grid
        anchors.top: section.bottom
        anchors.topMargin: Theme.u(4)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.u(8)
        anchors.rightMargin: Theme.u(8)
        // Clear of the home indicator, and of the keyboard while searching.
        bottomMargin: Theme.u(29) + Keyboard.height
        clip: true
        cellWidth: width / 4
        cellHeight: Theme.u(97 + 4)
        model: all.entries
        // The grid takes drags that start on it, so the swipe down to close
        // is the grid being pulled down past its top. The list itself stays
        // put there and the panel moves instead (gridDown).
        boundsBehavior: Flickable.DragAndOvershootBounds
        boundsMovement: Flickable.StopAtBounds
        onDraggingVerticallyChanged: if (!draggingVertically) all.downEnded()
        delegate: Item {
            id: cell
            required property string modelData
            width: grid.cellWidth
            height: grid.cellHeight

            AppButton {
                onWall: false
                visible: cell.modelData !== ""
                width: parent.width
                appKey: cell.modelData
                dense: false
                onLaunch: (key, origin) => all.launch(key, origin)
                onHeld: (b) => menu.openFor(b, all.isOnHome(b.appKey))
            }
            ToolsGroup {
                visible: cell.modelData === ""
                width: parent.width
                apps: all.tools
                onOpened: folder.open = true
            }
        }
    }

    DragHandler {
        id: headerDrag
        target: null
        xAxis.enabled: false
        onActiveChanged: if (!active) all.downEnded()
    }

    // The Tools group, opened.
    Item {
        id: folder
        property bool open: false
        anchors.fill: parent
        visible: open || dim.opacity > 0

        Rectangle {
            id: dim
            anchors.fill: parent
            color: "black"
            opacity: folder.open ? 0.6 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            MouseArea { anchors.fill: parent; onClicked: folder.open = false }
        }
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(200)
            spacing: Theme.u(16)
            opacity: folder.open ? 1 : 0
            scale: folder.open ? 1 : 0.9
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Tools"
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(22)
                font.weight: Theme.weight(Font.DemiBold)
            }
            Rectangle {
                width: Theme.u(320)
                height: toolsGrid.height + Theme.u(28)
                radius: Theme.u(36)
                color: Theme.folder
                Grid {
                    id: toolsGrid
                    anchors.centerIn: parent
                    columns: 3
                    rowSpacing: Theme.u(4)
                    Repeater {
                        model: folder.open ? all.tools : []
                        AppButton {
                            required property string modelData
                            onWall: false
                            width: Theme.u(96)
                            appKey: modelData
                            dense: false
                            onLaunch: (key, origin) => {
                                folder.open = false
                                all.launch(key, origin)
                            }
                            onHeld: (b) => menu.openFor(b, all.isOnHome(b.appKey))
                        }
                    }
                }
            }
        }
    }

    LongPressMenu {
        id: menu
        anchors.fill: parent
        fromHome: false
        onLaunchApp: (key) => all.launch(key, Qt.point(all.width / 2, all.height / 2))
        onAddToHome: (key) => all.addToHome(key)
        onRemoveFromHome: (key) => { if (all.home) all.home.removeApp(key) }
        // Settings comes up with the app's page; get out of its way.
        onAppInfoOpened: all.closeRequested()
    }
}
