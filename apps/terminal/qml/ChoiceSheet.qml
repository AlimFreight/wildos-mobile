import QtQuick
import Wild.Ui

// Pick one of a few (Colours, Cursor, Bell, Default shell...). Fill the
// page with it and set open; options are [value, label] pairs.
Item {
    id: choice
    property bool open: false
    property string title
    property var options: []
    property string current
    signal picked(string value)

    anchors.fill: parent
    visible: open || scrim.opacity > 0
    z: 50

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: choice.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea {
            anchors.fill: parent
            enabled: choice.open
            onClicked: choice.open = false
        }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: list.implicitHeight + Theme.u(10 + 5 + 16) + Theme.u(28) + Theme.bottomInset
        open: choice.open
        onClosed: choice.open = false

        Column {
            id: list
            width: parent.width
            spacing: Theme.u(14)
            Label {
                width: parent.width
                text: choice.title
                size: 20
                weight: 600
            }
            ListGroup {
                width: parent.width
                Repeater {
                    model: choice.options
                    BoardRow {
                        required property var modelData
                        title: modelData[1]
                        minHeight: 54
                        Icon {
                            visible: modelData[0] === choice.current
                            name: "check"
                            size: 22
                            color: Theme.accent
                        }
                        onClicked: {
                            choice.picked(modelData[0])
                            choice.open = false
                        }
                    }
                }
            }
        }
    }
}
