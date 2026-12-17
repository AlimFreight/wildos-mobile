import QtQuick
import Wild.Ui
import WildCamera.Backend

// The photos taken since the camera opened over the lock screen, newest
// first, swiped through full screen. Nothing older is reachable from here:
// the rest of the library waits behind the lock.
Item {
    id: viewer
    property bool shown: false
    function open() { if (Backend.sessionCaptures.length > 0) { list.currentIndex = 0; shown = true } }
    function close() { shown = false }

    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

    onShownChanged: shown ? BackHandlers.add(viewer, close) : BackHandlers.remove(viewer)

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        // Taps here stay off the viewfinder.
        MouseArea { anchors.fill: parent }
    }

    ListView {
        id: list
        anchors.fill: parent
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        boundsBehavior: Flickable.StopAtBounds
        model: viewer.shown ? Backend.sessionCaptures : []
        delegate: Image {
            required property string modelData
            width: list.width
            height: list.height
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize: Qt.size(list.width * 2, list.height * 2)
            source: "file://" + modelData.split("/").map(encodeURIComponent).join("/")
        }
    }

    Row {
        x: Theme.u(16)
        y: Theme.topInset + Theme.u(8)
        spacing: Theme.u(12)
        RoundButton {
            icon: "back"
            onClicked: viewer.close()
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            Label {
                text: Backend.sessionCaptures.length === 1 ? qsTr("1 photo taken now")
                                                           : qsTr("%1 of %2 taken now").arg(list.currentIndex + 1).arg(Backend.sessionCaptures.length)
                size: 16
                weight: 600
            }
            Label {
                text: qsTr("Unlock to see all your photos")
                size: 13
                color: Theme.textSecondary
            }
        }
    }
}
