import QtQuick
import Wild.Ui

// Pictures handed over by the share sheet. Sending them needs picture
// messaging (MMS), which this phone does not have set up yet, so the strip
// says that rather than pretending they will go.
Column {
    id: strip
    property var attachments: []
    signal remove(int index)

    visible: attachments.length > 0
    spacing: Theme.u(6)
    bottomPadding: Theme.u(4)

    Row {
        spacing: Theme.u(8)
        Repeater {
            model: strip.attachments
            delegate: Item {
                id: thumb
                required property string modelData
                required property int index
                width: Theme.u(64)
                height: width
                RoundedImage {
                    anchors.fill: parent
                    radius: Theme.u(Theme.radiusThumb)
                    source: "file://" + thumb.modelData.split("/").map(encodeURIComponent).join("/")
                    sourceSize: Qt.size(192, 192)
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: -Theme.u(6)
                    width: Theme.u(24)
                    height: width
                    radius: width / 2
                    color: Theme.surface3
                    border.color: Theme.bgApp
                    border.width: Theme.u(2)
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Remove picture")
                    Icon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 12
                        }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(10)
                        onClicked: strip.remove(thumb.index)
                    }
                }
            }
        }
    }
    Label {
        width: strip.width
        text: qsTr("Pictures need picture messaging, which is not set up on this phone yet. Remove them to send text.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
