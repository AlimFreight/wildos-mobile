import QtQuick
import Wild.Ui
import WildKeyboard
import WildKeyboard.Backend

// Keyboard settings, opened from the cog in place of the keys. The same
// keyboard.conf keys Settings > System shows (docs/settings-keys.md);
// each change applies at once.
Rectangle {
    id: panel
    property real s: 1
    signal done()
    signal clearedLearned()

    color: KeyColours.panel

    readonly property var rows: [
        { key: "predictions", title: qsTr("Suggestions"), on: System.predictions },
        { key: "autocorrect", title: qsTr("Fix typos on space"), on: System.autocorrect },
        { key: "swipeTyping", title: qsTr("Swipe to type"), on: System.swipeTyping },
        { key: "autoCapitalise", title: qsTr("Capital at the start of a sentence"), on: System.autoCapitalise },
        { key: "doubleSpaceFullStop", title: qsTr("Full stop on two spaces"), on: System.doubleSpaceFullStop },
        { key: "learning", title: qsTr("Learn new words"), on: System.learning },
        { key: "haptics", title: qsTr("Tick on each key"), on: System.haptics }
    ]

    Text {
        x: Math.round(16 * panel.s)
        y: Math.round(4 * panel.s)
        height: Math.round(36 * panel.s)
        verticalAlignment: Text.AlignVCenter
        text: qsTr("Keyboard")
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Math.round(17 * panel.s)
        font.weight: Theme.weight(Font.DemiBold)
    }
    Rectangle {
        id: doneButton
        anchors.right: parent.right
        anchors.rightMargin: Math.round(12 * panel.s)
        y: Math.round(6 * panel.s)
        height: Math.round(32 * panel.s)
        width: doneText.implicitWidth + Math.round(24 * panel.s)
        radius: 10 * panel.s
        color: doneArea.pressed ? KeyColours.chipPressed : KeyColours.chip
        Text {
            id: doneText
            anchors.centerIn: parent
            text: qsTr("Done")
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Math.round(14 * panel.s)
            font.weight: Theme.weight(Font.DemiBold)
        }
        MouseArea { id: doneArea; anchors.fill: parent; onClicked: panel.done() }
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
            width: list.width
            Repeater {
                model: panel.rows
                Item {
                    width: column.width
                    height: Math.round(48 * panel.s)
                    Text {
                        x: Math.round(16 * panel.s)
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - sw.width - Math.round(32 * panel.s)
                        elide: Text.ElideRight
                        text: modelData.title
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Math.round(15 * panel.s)
                    }
                    Switch {
                        id: sw
                        anchors.right: parent.right
                        anchors.rightMargin: Math.round(16 * panel.s)
                        anchors.verticalCenter: parent.verticalCenter
                        checked: modelData.on
                        onToggled: (on) => System.set(modelData.key, on)
                    }
                    Rectangle {
                        anchors.bottom: parent.bottom
                        x: Math.round(16 * panel.s)
                        width: parent.width - 2 * x
                        height: 1
                        color: KeyColours.line
                    }
                }
            }
            // How long copied text stays in the clipboard panel.
            Item {
                width: column.width
                height: Math.round(48 * panel.s)
                readonly property var choices: [15, 60, 1440]
                Text {
                    x: Math.round(16 * panel.s)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Keep copied text for")
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round(15 * panel.s)
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: Math.round(16 * panel.s)
                    anchors.verticalCenter: parent.verticalCenter
                    text: System.clipboardMinutes >= 1440 ? qsTr("A day")
                          : System.clipboardMinutes >= 60 ? qsTr("An hour") : qsTr("15 minutes")
                    color: Theme.textSecondary
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round(15 * panel.s)
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        const i = parent.choices.indexOf(System.clipboardMinutes)
                        System.set("clipboardMinutes", parent.choices[(i + 1) % parent.choices.length])
                    }
                }
            }
            Item {
                width: column.width
                height: Math.round(56 * panel.s)
                Text {
                    x: Math.round(16 * panel.s)
                    anchors.verticalCenter: parent.verticalCenter
                    text: forget.cleared ? qsTr("Learned words cleared") : qsTr("Clear learned words")
                    color: forget.cleared ? Theme.textSecondary : Theme.textDestructive
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round(15 * panel.s)
                }
                MouseArea {
                    id: forget
                    property bool cleared: false
                    anchors.fill: parent
                    onClicked: {
                        Predictor.clearLearned()
                        Clips.clear()
                        cleared = true
                        panel.clearedLearned()
                    }
                }
            }
        }
    }
}
