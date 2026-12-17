import QtQuick
import Wild.Ui
import WildKeyboard

// The row of accented letters a held key offers. The finger slides along
// it; the letter under the finger carries the accent fill and is typed on
// release.
Item {
    id: picker
    property var key: null
    property var options: []      // strings
    property int index: 0
    property real s: 1
    property real panelWidth: 390

    // Wide enough for the longest choice (".co.uk" on an address's full stop).
    readonly property real cell: Math.min(70, Math.max(36, options.reduce((m, o) => Math.max(m, o.length), 0) * 12 + 8))
    readonly property real pad: 4
    readonly property real rowWidth: options.length * cell + 2 * pad
    readonly property real rowLeft: key ? Math.max(2, Math.min(panelWidth - 2 - rowWidth, key.x + key.w / 2 - cell / 2 - pad)) : 0
    readonly property real rowTop: key ? Math.max(1, key.y - 54) : 0

    visible: key !== null && options.length > 0
    x: Math.round(rowLeft * s)
    y: Math.round(rowTop * s)
    width: Math.round(rowWidth * s)
    height: Math.round(52 * s)

    // Which option a point (design points, panel coordinates) is over.
    function optionAt(px) {
        var i = Math.floor((px - rowLeft - pad) / cell)
        return Math.max(0, Math.min(options.length - 1, i))
    }

    Rectangle {
        anchors.fill: parent
        radius: 12 * picker.s
        color: KeyColours.fn
        border.color: KeyColours.shadow
        border.width: 1
    }

    Repeater {
        model: picker.options
        Item {
            x: Math.round((picker.pad + index * picker.cell) * picker.s)
            y: Math.round(picker.pad * picker.s)
            width: Math.round(picker.cell * picker.s)
            height: picker.height - 2 * y
            AccentFill {
                anchors.fill: parent
                radius: 8 * picker.s
                visible: index === picker.index
            }
            Text {
                anchors.centerIn: parent
                text: modelData
                color: index === picker.index ? Theme.accentInk : Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Math.round((modelData.length > 1 ? 16 : 24) * picker.s)
                renderType: Text.QtRendering
            }
        }
    }
}
