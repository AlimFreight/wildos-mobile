import QtQuick
import Wild.Ui
import Zignal

// While the encrypted store opens: the mark, nothing else.
Item {
    id: page
    property var app
    property Item pageStack

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }
    Mark {
        anchors.centerIn: parent
        size: 88
    }
}
