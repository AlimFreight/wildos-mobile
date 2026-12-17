import QtQuick
import WildShell
import WildShell.Backend
import "tiles.js" as Tiles

// Edit controls (EditControls board): which tiles the pull-down shows. First
// pull, Expanded only and Available, four across; a red badge takes a tile
// out to Available, a green one puts it back. Hold a tile and drag it to
// reorder it or move it to another section. Every change is saved at once
// (shell.conf, QuickSettings); Reset to default puts the board's layout back.
Item {
    id: edit
    property bool shown: false
    signal done()

    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

    // The sections as shown; the saved layout unless a tile is being dragged.
    property var sections: [[], [], []]
    function load() {
        sections = [QuickSettings.firstPull.slice(), QuickSettings.expandedOnly.slice(), QuickSettings.available.slice()]
    }
    function save() {
        QuickSettings.setLayout(sections[0], sections[1])
    }
    Component.onCompleted: load()
    Connections {
        target: QuickSettings
        function onLayoutChanged() { if (edit.dragId === "") edit.load() }
    }

    // Geometry, in design points.
    readonly property real side: 22
    readonly property real colGap: 8
    readonly property real rowGap: 12
    readonly property real cell: (390 - 2 * side - 3 * colGap) / 4
    readonly property real tileH: 72
    readonly property real gridTop: 34 + 18 + 40 + 6 + 40
    function rows(n) { return Math.max(1, Math.ceil(n / 4)) }
    function gridHeight(n) { return rows(n) * tileH + (rows(n) - 1) * rowGap }
    // Top of each section's grid: a label 18 (then 20) under what is above,
    // 26 tall with its padding.
    readonly property var sectionTops: {
        const tops = []
        let y = gridTop
        for (let s = 0; s < 3; s++) {
            y += (s === 0 ? 18 : 20) + 16 + 10
            tops.push(y)
            y += gridHeight(sections[s].length)
        }
        return tops
    }
    function slotOf(id) {
        for (let s = 0; s < 3; s++) {
            const i = sections[s].indexOf(id)
            if (i >= 0) return { section: s, index: i }
        }
        return { section: 2, index: 0 }
    }

    Rectangle { anchors.fill: parent; color: Theme.panelGround }
    // The pull-down is still under this board: nothing here may reach it.
    MouseArea { anchors.fill: parent }

    StatusBar {
        anchors.left: parent.left
        anchors.right: parent.right
        ink: Theme.textPrimary
    }

    Item {
        x: Theme.u(22)
        y: Theme.u(34 + 18)
        width: parent.width - Theme.u(22 + 16)
        height: Theme.u(40)
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Edit controls"
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(28)
            font.weight: Theme.weight(Font.DemiBold)
            font.letterSpacing: -0.01 * Theme.u(28)
        }
        Rectangle {
            anchors.right: parent.right
            width: doneText.implicitWidth + Theme.u(36)
            height: parent.height
            radius: Theme.radiusControl
            color: Theme.textPrimary
            scale: doneTap.pressed ? 0.96 : 1
            Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
            Text {
                id: doneText
                anchors.centerIn: parent
                text: "Done"
                color: Theme.onPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
                font.weight: Theme.weight(Font.Bold)
            }
            MouseArea {
                id: doneTap
                anchors.fill: parent
                onClicked: edit.done()
            }
        }
    }

    Text {
        x: Theme.u(22)
        y: Theme.u(34 + 18 + 40 + 6)
        width: parent.width - Theme.u(44)
        text: "Hold and drag to reorder. Drag between sections to move."
        color: Theme.textSecondary
        font.family: Theme.fontUi
        font.weight: Theme.weight(Font.Normal)
        font.pixelSize: Theme.u(14)
        lineHeight: Theme.u(20)
        lineHeightMode: Text.FixedHeight
        wrapMode: Text.WordWrap
    }

    Repeater {
        model: ["First pull", "Expanded only", "Available"]
        Text {
            required property string modelData
            required property int index
            x: Theme.u(22)
            y: Theme.u(edit.sectionTops[index] - 26)
            text: modelData
            color: Theme.textSecondary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(13)
            font.weight: Theme.weight(Font.DemiBold)
        }
    }

    // Every tile, placed by its section and index, so a reorder moves the
    // tiles rather than rebuilding them (the finger stays on its tile).
    Repeater {
        model: QuickSettings.allTiles
        Item {
            id: cellItem
            required property string modelData
            readonly property var slot: edit.slotOf(modelData)
            readonly property bool dragged: edit.dragId === modelData
            width: Theme.u(edit.cell)
            height: Theme.u(edit.tileH)
            x: dragged ? edit.dragPos.x - width / 2
                       : Theme.u(edit.side + (slot.index % 4) * (edit.cell + edit.colGap))
            y: dragged ? edit.dragPos.y - height / 2
                       : Theme.u(edit.sectionTops[slot.section] + Math.floor(slot.index / 4) * (edit.tileH + edit.rowGap))
            z: dragged ? 2 : 1
            scale: dragged ? 1.06 : 1
            Behavior on x { enabled: (!cellItem.dragged) && !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
            Behavior on y { enabled: (!cellItem.dragged) && !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }

            ControlTile {
                anchors.fill: parent
                tileId: cellItem.modelData
                editing: true
            }

            MouseArea {
                anchors.fill: parent
                pressAndHoldInterval: 300
                preventStealing: cellItem.dragged
                onPressAndHold: (mouse) => {
                    edit.dragId = cellItem.modelData
                    edit.dragPos = mapToItem(edit, mouse.x, mouse.y)
                }
                onPositionChanged: (mouse) => {
                    if (!cellItem.dragged) return
                    edit.dragPos = mapToItem(edit, mouse.x, mouse.y)
                    edit.dragTo(edit.dragPos)
                }
                onReleased: if (cellItem.dragged) edit.drop()
                onCanceled: if (cellItem.dragged) edit.drop()
            }

            // Remove (red, minus) from the pull-down; add (green, plus) to it.
            Rectangle {
                readonly property bool adding: cellItem.slot.section === 2
                x: parent.width - width + Theme.u(6)
                y: -Theme.u(6)
                width: Theme.u(24)
                height: width
                radius: width / 2
                color: adding ? "#3ddc84" : "#e5484d"
                border.color: Theme.bgApp
                border.width: Theme.u(2)
                visible: !cellItem.dragged
                Glyph {
                    anchors.centerIn: parent
                    size: Theme.u(12)
                    path: parent.adding ? "M12 5v14M5 12h14" : "M5 12h14"
                }
                // 44pt to touch, centred on the badge.
                MouseArea {
                    anchors.centerIn: parent
                    width: Theme.u(44)
                    height: width
                    onClicked: parent.adding ? edit.add(cellItem.modelData) : edit.remove(cellItem.modelData)
                }
            }
        }
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.u(10 + 5 + 10 + 40)
        width: resetText.implicitWidth + Theme.u(32)
        height: Theme.u(40)
        radius: Theme.radiusControl
        color: resetTap.pressed ? Theme.controlPressed : Theme.controlFill
        Text {
            id: resetText
            anchors.centerIn: parent
            text: "Reset to default"
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(14)
            font.weight: Theme.weight(Font.DemiBold)
        }
        MouseArea {
            id: resetTap
            anchors.fill: parent
            onClicked: QuickSettings.resetLayout()
        }
    }

    function remove(id) {
        const s = slotOf(id)
        if (s.section === 2) return
        const next = sections.map(l => l.filter(x => x !== id))
        next[2].push(id)
        sections = next
        save()
    }
    function add(id) {
        const next = sections.map(l => l.filter(x => x !== id))
        // Into the first pull while it has room for a page, else expanded.
        next[next[0].length < 8 ? 0 : 1].push(id)
        sections = next
        save()
    }

    // Dragging: the tile follows the finger and its slot follows it into
    // whichever section and place it is over.
    property string dragId: ""
    property point dragPos: Qt.point(0, 0)
    function dragTo(p) {
        const y = p.y / Theme.scale
        const x = p.x / Theme.scale
        let section = 0
        for (let s = 0; s < 3; s++) {
            if (y >= sectionTops[s] - 26) section = s
        }
        const row = Math.max(0, Math.floor((y - sectionTops[section] + rowGap / 2) / (tileH + rowGap)))
        const col = Math.max(0, Math.min(3, Math.floor((x - side + colGap / 2) / (cell + colGap))))
        const next = sections.map(l => l.filter(t => t !== dragId))
        const index = Math.min(next[section].length, row * 4 + col)
        const from = slotOf(dragId)
        if (from.section === section && from.index === index) return
        next[section].splice(index, 0, dragId)
        sections = next
    }
    function drop() {
        dragId = ""
        save()
    }
}
