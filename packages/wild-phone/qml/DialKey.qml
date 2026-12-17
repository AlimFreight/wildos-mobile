import QtQuick
import Wild.Ui

// A keypad key from the prototype's dialer: 80 point #1d1f21 circle, a 32
// point light digit and 10 point letters with wide tracking.
Item {
    id: key
    property string digit
    property string letters
    property real size: 80
    signal pressed()
    signal held()

    width: Theme.u(size)
    height: Theme.u(size)
    Accessible.role: Accessible.Button
    Accessible.name: digit

    Rectangle {
        anchors.fill: parent
        radius: Theme.cornerFor(width)
        color: area.pressed ? Theme.surface4 : Theme.surface2
        Behavior on color { ColorAnimation { duration: Theme.pressMs } }
    }
    Column {
        anchors.centerIn: parent
        spacing: Theme.u(1)
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: key.digit
            size: 34 * key.size / 80
            weight: 300
            lineHeight: 1
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(12)
            text: key.letters
            size: 11
            weight: 600
            tracking: 0.12
            color: Theme.textSecondary
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: key.pressed()
        onPressAndHold: key.held()
    }
}
