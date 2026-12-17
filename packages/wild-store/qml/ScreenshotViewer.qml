import QtQuick
import Wild.Ui
import WildStore

// A screenshot at full size over black, swiped sideways through the rest.
// Fades in and out; the close button and Back both dismiss it.
Rectangle {
    id: viewer
    property var shots: []
    property bool open: false

    function show(index) {
        list.positionViewAtIndex(index, ListView.Beginning)
        list.currentIndex = index
        open = true
    }

    color: "#000000"
    opacity: open ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

    // Swallows taps so nothing under the viewer reacts.
    MouseArea { anchors.fill: parent }

    ListView {
        id: list
        anchors.fill: parent
        anchors.topMargin: Theme.topInset + Theme.u(64)
        anchors.bottomMargin: Theme.u(24) + Theme.bottomInset
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        boundsBehavior: Flickable.StopAtBounds
        model: viewer.open ? viewer.shots : []
        delegate: Item {
            required property var modelData
            width: list.width
            height: list.height
            Image {
                anchors.fill: parent
                anchors.margins: Theme.u(12)
                source: modelData.full
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                sourceSize.width: width * 2
            }
        }
    }

    RoundButton {
        x: Theme.u(16)
        y: Theme.topInset + Theme.u(14)
        icon: "close"
        Accessible.name: qsTr("Close")
        onClicked: viewer.open = false
    }
}
