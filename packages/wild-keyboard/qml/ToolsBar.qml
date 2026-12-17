import QtQuick
import Wild.Ui
import WildKeyboard

// The row above the keys (Conversation board v4). With suggestions off: the
// settings cog, the clipboard, cursor left and right, and the "Turn on
// suggestions" pill. With them on: the cog, then three suggestions in equal
// columns with rules between, the best in the middle in semibold; there
// the cog brings the tools back for a moment. A word the keyboard would
// replace on space shows in quotes, to keep it as typed. A pull down on the
// row puts the keyboard away.
Item {
    id: bar
    property bool suggestionsOn: false
    // A password or PIN: no clipboard and no suggestions to offer.
    property bool sensitive: false
    // Whether the field takes words at all (not digits, addresses or secrets):
    // elsewhere the suggestions pill has nothing to turn on.
    property bool canSuggest: true
    property bool toolsShown: false      // the tools, while suggestions are on
    property var items: []               // best first: [{ text, verbatim }]
    property real s: 1
    readonly property bool tools: !suggestionsOn || toolsShown

    signal picked(var item)
    signal dismissed()
    signal settings()
    signal clipboard()
    signal cursor(int direction)
    signal toggleSuggestions()
    signal showTools(bool shown)

    readonly property color ink: Theme.dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.85) : Qt.rgba(20 / 255, 22 / 255, 24 / 255, 0.75)
    readonly property var slots: [items.length > 1 ? items[1] : null,
                                  items.length > 0 ? items[0] : null,
                                  items.length > 2 ? items[2] : null]

    function display(item) {
        if (!item)
            return ""
        return item.verbatim ? "“" + item.text + "”" : item.text
    }

    // Board geometry: 4 points in from the panel's content, 40 point cells.
    function cellX(i) { return Math.round((4 + i * 44) * s) }
    readonly property real cell: Math.round(40 * s)
    readonly property real rowHeight: Math.round(40 * s)

    // Which control a point is over: "cog", "clip", "left", "right", "pill",
    // or "slot0".."slot2"; "" for none.
    function hit(x) {
        if (x < cellX(0) + cell)
            return "cog"
        if (tools) {
            if (x >= cellX(1) && x < cellX(1) + cell) return sensitive ? "" : "clip"
            if (x >= cellX(2) && x < cellX(2) + cell) return "left"
            if (x >= cellX(3) && x < cellX(3) + cell) return "right"
            if (x >= pill.x) return pill.visible ? "pill" : ""
            return ""
        }
        const i = Math.max(0, Math.min(2, Math.floor((x - columns.x) / (columns.width / 3))))
        return slots[i] ? "slot" + i : ""
    }
    property string pressedPart: ""

    Repeater {
        model: bar.tools ? [["cog", "M12 9a3 3 0 1 0 0 6a3 3 0 1 0 0-6z M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"],
                                ["clip", "M9 3h6a1 1 0 0 1 1 1v2a1 1 0 0 1-1 1H9a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M16 5h2a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2h2"],
                                ["left", "M15 18l-6-6 6-6"],
                                ["right", "M9 18l6-6-6-6"]]
                             : [["cog", "M12 9a3 3 0 1 0 0 6a3 3 0 1 0 0-6z M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"]]
        Item {
            x: bar.cellX(index)
            width: bar.cell
            height: bar.rowHeight
            Rectangle {
                anchors.centerIn: parent
                width: parent.width - 4 * bar.s
                height: width
                radius: 10 * bar.s
                color: KeyColours.letter
                visible: bar.pressedPart === modelData[0]
            }
            visible: !(bar.sensitive && modelData[0] === "clip")
            Icon {
                anchors.centerIn: parent
                path: modelData[1]
                size: 20
                color: bar.ink
            }
        }
    }

    // "Turn on suggestions": 32 high, 12 points of padding, radius 10.
    Rectangle {
        id: pill
        visible: bar.tools && bar.canSuggest
        anchors.right: parent.right
        anchors.rightMargin: Math.round(4 * bar.s)
        y: Math.round((bar.rowHeight - height) / 2)
        height: Math.round(32 * bar.s)
        width: pillText.implicitWidth + Math.round(24 * bar.s)
        radius: 10 * bar.s
        color: bar.pressedPart === "pill" ? KeyColours.chipPressed : KeyColours.chip
        Text {
            id: pillText
            anchors.centerIn: parent
            text: bar.suggestionsOn ? qsTr("Turn off suggestions") : qsTr("Turn on suggestions")
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Math.round(14 * bar.s)
            font.weight: Theme.weight(Font.DemiBold)
            renderType: Text.QtRendering
        }
    }

    // Three equal columns after the cog, 17 point text, 1 point rules.
    Item {
        id: columns
        visible: !bar.tools
        x: bar.cellX(0) + bar.cell
        width: parent.width - x - Math.round(4 * bar.s)
        height: bar.rowHeight
        Repeater {
            model: 3
            Item {
                x: index * columns.width / 3
                width: columns.width / 3
                height: columns.height
                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 6 * bar.s, label.implicitWidth + 24 * bar.s)
                    height: Math.round(32 * bar.s)
                    radius: 10 * bar.s
                    color: KeyColours.letter
                    visible: bar.pressedPart === "slot" + index
                }
                Text {
                    id: label
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 8 * bar.s)
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: bar.display(bar.slots[index])
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round(17 * bar.s)
                    font.weight: index === 1 ? Font.DemiBold : Font.Normal
                    renderType: Text.QtRendering
                }
                Rectangle {
                    visible: index < 2
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1
                    height: label.font.pixelSize * 1.21
                    color: KeyColours.fn
                }
            }
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: KeyColours.line
    }

    MouseArea {
        anchors.fill: parent
        property real startY: 0
        property bool pulled: false
        onPressed: (mouse) => {
            startY = mouse.y
            pulled = false
            bar.pressedPart = bar.hit(mouse.x)
        }
        onPositionChanged: (mouse) => {
            if (mouse.y - startY > 12 * bar.s) {
                pulled = true
                bar.pressedPart = ""
            }
        }
        onReleased: (mouse) => {
            const part = bar.pressedPart
            bar.pressedPart = ""
            if (pulled && mouse.y - startY > 30 * bar.s) {
                bar.dismissed()
                return
            }
            if (part === "cog") {
                if (bar.tools)
                    bar.settings()
                else
                    bar.showTools(true)
            } else if (part === "clip") {
                bar.clipboard()
            } else if (part === "left" || part === "right") {
                bar.cursor(part === "left" ? -1 : 1)
            } else if (part === "pill") {
                bar.toggleSuggestions()
            } else if (part.startsWith("slot")) {
                bar.picked(bar.slots[Number(part.slice(4))])
            }
        }
        onCanceled: bar.pressedPart = ""
    }
}
