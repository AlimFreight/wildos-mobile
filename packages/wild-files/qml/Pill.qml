import QtQuick
import Wild.Ui

// The 40 point text button from the title row (Select, Cancel), here also
// for the sort order: 15 point semibold on 8% white, 16 point corners.
Rectangle {
    id: pill
    property string text
    signal clicked()

    height: Theme.u(40)
    width: label.implicitWidth + Theme.u(32)
    radius: Theme.u(16)
    color: Theme.controlFill
    Accessible.role: Accessible.Button
    Accessible.name: text

    Label {
        id: label
        anchors.centerIn: parent
        text: pill.text
        size: 15
        weight: 600
    }
    Pressable {
        anchors.fill: parent
        anchors.margins: -Theme.u(4)
        radius: Theme.u(16)
        onClicked: pill.clicked()
    }
}
