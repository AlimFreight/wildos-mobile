import QtQuick
import Wild.Ui
import WildKeyboard

// One key as drawn on the Conversation board: a letter key with a 1 point
// shadow, or a darker key for shift, backspace, 123 and return (colours in
// KeyColours). Sizes come from the key's design-point rectangle.
Item {
    id: cap
    property var key
    property bool pressed: false
    property string shift: "off" // off, auto, once, lock
    property real s: 1 // pixels per design point

    readonly property bool letterLike: key.kind === "char" || key.kind === "space"
    readonly property bool upper: shift !== "off"

    x: Math.round(key.x * s)
    y: Math.round(key.y * s)
    width: Math.round((key.x + key.w) * s) - x
    height: Math.round(key.h * s)

    Rectangle {
        visible: cap.key.shadow
        y: 1
        width: parent.width
        height: parent.height
        radius: 8 * cap.s
        color: KeyColours.shadow
    }

    Rectangle {
        anchors.fill: parent
        radius: 8 * cap.s
        color: cap.letterLike ? (cap.pressed ? KeyColours.letterPressed : KeyColours.letter)
                              : (cap.pressed ? KeyColours.fnPressed
                                             : (cap.key.kind === "shift" && cap.upper ? KeyColours.shiftOn : KeyColours.fn))
    }

    Text {
        visible: cap.key.kind !== "shift" && cap.key.kind !== "backspace" && !cap.key.icon
        anchors.centerIn: parent
        text: cap.key.kind === "char" && cap.upper && cap.key.label.length === 1 && cap.key.label !== "ß"
              ? cap.key.label.toUpperCase() : cap.key.label
        anchors.verticalCenterOffset: cap.key.sub ? -6 * cap.s : 0
        color: cap.key.kind === "space" ? Theme.textSecondary : Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Math.round((cap.key.kind === "char" ? (cap.key.label.length > 1 ? 16 : cap.key.w > 100 ? 24 : 21)
                                   : cap.key.kind === "space" ? 15
                                   : cap.key.label.length > 3 ? 16 : cap.key.label === "#+=" ? 15 : 16) * cap.s)
        renderType: Text.QtRendering
    }

    // A dial pad key's letters, under its digit.
    Text {
        visible: !!cap.key.sub
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 12 * cap.s
        text: cap.key.sub || ""
        color: Theme.textSecondary
        font.family: Theme.fontUi
        font.pixelSize: Math.round(10 * cap.s)
        font.letterSpacing: 1.5 * cap.s
        renderType: Text.QtRendering
    }

    // Shift: an outline arrow; filled for the next letter, filled with a
    // bar under it for caps lock.
    Icon {
        visible: cap.key.kind === "shift"
        anchors.centerIn: parent
        path: cap.shift === "lock" ? "M12 3l8 8h-5v5H9v-5H4z M8 20h8" : "M12 4l8 8h-5v8H9v-8H4z"
        size: 20
        filled: cap.upper && cap.shift !== "lock"
        color: cap.upper ? KeyColours.shiftOnInk : Theme.textPrimary
    }
    Icon {
        visible: cap.key.kind === "shift" && cap.shift === "lock"
        anchors.centerIn: parent
        path: "M12 3l8 8h-5v5H9v-5H4z"
        size: 20
        filled: true
        color: KeyColours.shiftOnInk
    }

    // The emoji key: a smiling face, its eyes drawn heavier as on the board.
    Icon {
        visible: cap.key.icon === "emoji"
        anchors.centerIn: parent
        path: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0 -18 0z M8 14s1.5 2 4 2 4-2 4-2"
        size: 22
        }
    Icon {
        visible: cap.key.icon === "emoji"
        anchors.centerIn: parent
        path: "M9 9.5h.01M15 9.5h.01"
        size: 22
        }

    Icon {
        visible: cap.key.kind === "backspace"
        anchors.centerIn: parent
        path: "M21 5H9l-6 7 6 7h12a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1z M17 9l-5 6M12 9l5 6"
        size: 22
        }
}
