import QtQuick
import Wild.Ui

// A number wheel (hours, minutes, seconds): flick it and it settles on the
// number in the middle band, which is the value.
ListView {
    id: wheel
    property int count: 60
    property int value: 0
    readonly property real rowHeight: Theme.u(56)
    signal picked(int value)

    width: Theme.u(96)
    height: rowHeight * 3
    clip: true
    model: count
    snapMode: ListView.SnapToItem
    highlightRangeMode: ListView.StrictlyEnforceRange
    preferredHighlightBegin: rowHeight
    preferredHighlightEnd: rowHeight * 2
    boundsBehavior: Flickable.StopAtBounds
    Component.onCompleted: positionViewAtIndex(value, ListView.Center)
    onValueChanged: if (currentIndex !== value) currentIndex = value
    onCurrentIndexChanged: if (currentIndex !== value) { value = currentIndex; picked(value) }
    Accessible.role: Accessible.SpinBox
    Accessible.name: String(value)

    delegate: Item {
        required property int index
        width: wheel.width
        height: wheel.rowHeight
        Label {
            anchors.centerIn: parent
            text: String(index).padStart(2, "0")
            size: 40
            weight: index === wheel.currentIndex ? 300 : 250
            color: index === wheel.currentIndex ? Theme.textPrimary : Theme.textTertiary
            opacity: index === wheel.currentIndex ? 1 : 0.6
        }
    }
    // The band the value sits in.
    Rectangle {
        parent: wheel
        y: wheel.rowHeight
        width: wheel.width
        height: wheel.rowHeight
        radius: Theme.u(14)
        color: Theme.controlFill
        z: -1
    }
}
