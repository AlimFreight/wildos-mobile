import QtQuick
import Wild.Ui

// Cancel, an optional title and Done across the top of the customise pages.
Item {
    id: bar
    property string title
    signal cancel()
    signal done()

    height: Theme.u(14) + Theme.u(40)

    Button {
        x: Theme.u(16)
        y: Theme.u(14)
        size: "small"
        style: "secondary"
        text: qsTr("Cancel")
        onClicked: bar.cancel()
    }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(14) + (Theme.u(40) - height) / 2
        visible: bar.title.length > 0
        text: bar.title
        size: 16
        weight: 600
    }
    Button {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        y: Theme.u(14)
        size: "small"
        style: "primary"
        text: qsTr("Done")
        onClicked: bar.done()
    }
}
