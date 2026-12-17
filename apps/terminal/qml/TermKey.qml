import QtQuick
import Wild.Ui

// One key of Terminal's own keyboard or of the extra keys. A key with
// alternatives offers them when held: slide to one and let go. Keys that
// repeat (arrows, Delete) keep going while held.
Rectangle {
    id: key
    property string label
    property string iconPath
    property real fontSize: 18
    property string family: Theme.fontUi
    property int weight: 400
    property color fill: TermColours.key
    property color ink: TermColours.ink
    property var alternatives: []
    property bool repeats: false
    property real flex: 1
    signal tapped()
    signal chose(string text)

    radius: Theme.u(8)
    color: area.pressed && !popup.visible ? TermColours.pressed(fill) : fill
    Accessible.role: Accessible.Button
    Accessible.name: label

    Label {
        anchors.centerIn: parent
        visible: key.iconPath.length === 0
        text: key.label
        size: key.fontSize
        weight: key.weight
        font.family: key.family
        color: key.ink
    }
    Icon {
        anchors.centerIn: parent
        visible: key.iconPath.length > 0
        path: key.iconPath
        size: 20
        strokeWidth: 1.8
        color: key.ink
    }

    // Held alternatives, above the key and kept inside the keyboard's width.
    Rectangle {
        id: popup
        property int chosen: 0
        visible: false
        z: 10
        readonly property real cell: Theme.u(38)
        width: cell * key.alternatives.length + Theme.u(8)
        height: Theme.u(50)
        radius: Theme.u(10)
        color: TermColours.popup
        y: -height - Theme.u(6)
        x: {
            const wanted = (key.width - width) / 2
            const left = key.mapToItem(null, 0, 0).x
            const room = key.Window.width
            return Math.max(-left + Theme.u(4), Math.min(wanted, room - left - width - Theme.u(4)))
        }
        Row {
            anchors.centerIn: parent
            Repeater {
                model: key.alternatives
                Rectangle {
                    required property int index
                    required property string modelData
                    width: popup.cell
                    height: Theme.u(42)
                    radius: Theme.u(8)
                    color: index === popup.chosen ? Theme.accent : "transparent"
                    Label {
                        anchors.centerIn: parent
                        text: parent.modelData
                        size: 18
                        font.family: Prefs.mono
                        color: parent.index === popup.chosen ? "#13161b" : TermColours.ink
                    }
                }
            }
        }
    }

    Timer {
        id: repeat
        interval: 60
        repeat: true
        onTriggered: key.tapped()
    }
    Timer {
        id: repeatDelay
        interval: 420
        onTriggered: repeat.start()
    }

    MouseArea {
        id: area
        anchors.fill: parent
        pressAndHoldInterval: 380
        onPressed: if (key.repeats) { key.tapped(); repeatDelay.start() }
        onPressAndHold: {
            if (key.alternatives.length > 0) {
                popup.chosen = 0
                popup.visible = true
            }
        }
        onPositionChanged: (m) => {
            if (!popup.visible) return
            const p = mapToItem(popup, m.x, m.y)
            popup.chosen = Math.max(0, Math.min(key.alternatives.length - 1, Math.floor((p.x - Theme.u(4)) / popup.cell)))
        }
        onReleased: {
            repeatDelay.stop()
            repeat.stop()
            if (popup.visible) {
                popup.visible = false
                key.chose(key.alternatives[popup.chosen])
            } else if (!key.repeats && containsMouse) {
                key.tapped()
            }
        }
        onCanceled: {
            repeatDelay.stop()
            repeat.stop()
            popup.visible = false
        }
    }
}
