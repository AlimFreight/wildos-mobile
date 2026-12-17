import QtQuick
import Wild.Ui
import WildKeyboard
import WildKeyboard.Backend

// Recent copies, in place of the keys: tap one to type it. Kept in memory
// only, for System.clipboardMinutes, and never from password fields.
Rectangle {
    id: panel
    property real s: 1
    signal picked(string text)
    signal done()

    color: KeyColours.panel

    Text {
        x: Math.round(16 * panel.s)
        y: Math.round(4 * panel.s)
        height: Math.round(36 * panel.s)
        verticalAlignment: Text.AlignVCenter
        text: qsTr("Clipboard")
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Math.round(17 * panel.s)
        font.weight: Theme.weight(Font.DemiBold)
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Math.round(12 * panel.s)
        y: Math.round(6 * panel.s)
        spacing: Math.round(8 * panel.s)
        Repeater {
            model: Clips.clips.length > 0 ? [qsTr("Clear"), qsTr("Done")] : [qsTr("Done")]
            Rectangle {
                height: Math.round(32 * panel.s)
                width: t.implicitWidth + Math.round(24 * panel.s)
                radius: 10 * panel.s
                color: a.pressed ? KeyColours.chipPressed : KeyColours.chip
                Text {
                    id: t
                    anchors.centerIn: parent
                    text: modelData
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round(14 * panel.s)
                    font.weight: Theme.weight(Font.DemiBold)
                }
                MouseArea {
                    id: a
                    anchors.fill: parent
                    onClicked: modelData === qsTr("Clear") ? Clips.clear() : panel.done()
                }
            }
        }
    }

    Text {
        visible: Clips.clips.length === 0
        x: Math.round(24 * panel.s)
        width: parent.width - 2 * x
        y: Math.round(80 * panel.s)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: (System.clipboardMinutes >= 1440 ? qsTr("Text you copy shows here for a day.")
               : System.clipboardMinutes >= 60 ? qsTr("Text you copy shows here for an hour.")
               : qsTr("Text you copy shows here for 15 minutes."))
              + " " + qsTr("It stays on the phone, and nothing copied from a password field is kept.")
        color: Theme.textSecondary
        font.family: Theme.fontUi
        font.pixelSize: Math.round(15 * panel.s)
    }

    Flickable {
        id: list
        y: Math.round(44 * panel.s)
        width: parent.width
        height: parent.height - y - Math.round(29 * panel.s)
        clip: true
        contentHeight: column.height
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            x: Math.round(12 * panel.s)
            width: list.width - 2 * x
            spacing: Math.round(6 * panel.s)
            Repeater {
                model: Clips.clips
                Rectangle {
                    width: column.width
                    height: Math.round(52 * panel.s)
                    radius: 10 * panel.s
                    color: clipArea.pressed ? KeyColours.chipPressed : KeyColours.chip
                    Text {
                        x: Math.round(14 * panel.s)
                        width: parent.width - 2 * x
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.replace(/\s+/g, " ").trim()
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Math.round(15 * panel.s)
                    }
                    MouseArea {
                        id: clipArea
                        anchors.fill: parent
                        onClicked: panel.picked(modelData)
                    }
                }
            }
        }
    }
}
