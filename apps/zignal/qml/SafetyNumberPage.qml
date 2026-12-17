import QtQuick
import Wild.Ui
import Zignal

// Signal's safety number for a conversation: the same 60 digits both
// phones show when nobody is in the middle.
Page {
    id: page
    property var app
    property string thread
    property string who
    property string number
    property bool loaded: false
    title: qsTr("Safety number")

    Component.onCompleted: Signal.command({ op: "safety-number", thread: thread }, function (r) {
        page.number = r.safetyNumber || ""
        page.loaded = true
    })

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        size: 15
        color: Theme.textSecondary
        text: qsTr("Compare these numbers with the ones %1 sees in Signal, side by side or on a call. If they match, nobody is listening in between.").arg(page.who)
    }
    Gap { size: 24 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 20

        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.number.length === 60
            columns: 4
            columnSpacing: Theme.u(18)
            rowSpacing: Theme.u(12)
            Repeater {
                model: 12
                delegate: Text {
                    required property int index
                    text: page.number.substr(index * 5, 5)
                    color: Theme.textPrimary
                    font.family: "monospace"
                    font.pixelSize: Theme.fs(20)
                    font.letterSpacing: Theme.u(1)
                }
            }
        }
        Label {
            width: parent.width
            visible: page.loaded && page.number.length !== 60
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("There is no safety number until you have exchanged a message.")
            size: 15
            color: Theme.textSecondary
        }
    }
}
