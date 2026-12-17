import QtQuick
import Wild.Ui

// The composer row from the Conversation board: + button, a 46 point field
// with a #c58ee0 caret, and the send button that lights up with the accent
// once there is something to send (Proto.dc.html sendStyle). A strip above
// it shows the reply or edit in progress.
Item {
    id: composer
    property alias text: field.text
    property bool canSend: true
    property bool hasAttachments: false
    property string placeholder: qsTr("Message")
    // "", "reply" or "edit", with a line saying what.
    property string mode: ""
    property string modeText
    signal send(string text)
    signal attach()
    signal cancelMode()
    signal typed()

    readonly property bool ready: canSend && (field.text.trim().length > 0 || hasAttachments)

    height: Theme.u(8 + 10) + box.height + (strip.visible ? strip.height : 0)

    function focusField() { field.forceActiveFocus() }

    Rectangle {
        id: strip
        visible: composer.mode.length > 0
        x: Theme.u(12)
        width: parent.width - 2 * x
        height: Theme.u(44)
        radius: Theme.u(14)
        color: Theme.surface1
        Rectangle {
            width: Theme.u(3)
            x: Theme.u(10)
            y: Theme.u(9)
            height: parent.height - Theme.u(18)
            radius: width / 2
            color: Theme.accent
        }
        Column {
            x: Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - Theme.u(22 + 48)
            Label {
                text: composer.mode === "edit" ? qsTr("Editing") : qsTr("Replying")
                size: 12
                weight: 600
                color: Theme.accent
            }
            Label {
                width: parent.width
                text: composer.modeText
                size: 14
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }
        Item {
            anchors.right: parent.right
            width: Theme.u(44)
            height: parent.height
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Cancel")
            Icon { anchors.centerIn: parent; name: "close"; size: 18; color: Theme.textSecondary }
            MouseArea { anchors.fill: parent; onClicked: composer.cancelMode() }
        }
    }

    Rectangle {
        id: plus
        x: Theme.u(12)
        width: Theme.u(44)
        height: width
        anchors.verticalCenter: box.verticalCenter
        radius: width / 2
        color: Theme.surface2
        visible: composer.mode !== "edit"
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Add a photo, video or voice note")
        Icon {
            anchors.centerIn: parent
            name: "plus"
            size: 22
            }
        Pressable {
            anchors.fill: parent
            radius: width / 2
            onClicked: composer.attach()
        }
    }

    Rectangle {
        id: box
        anchors.left: plus.visible ? plus.right : parent.left
        anchors.leftMargin: plus.visible ? Theme.u(10) : Theme.u(12)
        anchors.right: sendButton.left
        anchors.rightMargin: Theme.u(10)
        anchors.top: strip.visible ? strip.bottom : parent.top
        anchors.topMargin: Theme.u(8)
        height: Math.max(Theme.u(46), Math.min(Theme.u(140), field.contentHeight + Theme.u(22)))
        radius: Theme.u(14)
        color: Theme.surface1
        border.color: Theme.border
        border.width: 1
        clip: true

        TextEdit {
            id: field
            x: Theme.u(18)
            width: parent.width - 2 * x
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(17)
            wrapMode: TextEdit.Wrap
            selectionColor: Theme.selection
            textFormat: TextEdit.PlainText
            onTextChanged: if (text.length > 0) composer.typed()
            cursorDelegate: Rectangle {
                width: Theme.u(2)
                color: Theme.selection
                visible: field.activeFocus || field.text.length > 0
                SequentialAnimation on opacity {
                    running: !Theme.reducedMotion
                    loops: Animation.Infinite
                    PropertyAction { value: 1 }
                    PauseAnimation { duration: 500 }
                    PropertyAction { value: 0 }
                    PauseAnimation { duration: 500 }
                }
            }
            Keys.onReturnPressed: (e) => {
                if (e.modifiers & Qt.ShiftModifier) { e.accepted = false; return }
                if (composer.ready) composer.send(field.text)
            }
            TextSelection {}
            Label {
                visible: field.text.length === 0 && !field.activeFocus
                anchors.verticalCenter: parent.verticalCenter
                text: composer.placeholder
                size: 17
                color: Theme.textSecondary
            }
        }
    }

    Item {
        id: sendButton
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        anchors.verticalCenter: box.verticalCenter
        width: Theme.u(46)
        height: width
        scale: composer.ready ? 1 : 0.92
        opacity: composer.ready ? 1 : 0.8
        Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
        Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        Accessible.role: Accessible.Button
        Accessible.name: composer.mode === "edit" ? qsTr("Save") : qsTr("Send")

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Theme.surface2
        }
        AccentFill {
            anchors.fill: parent
            opacity: composer.ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        }
        Icon {
            anchors.centerIn: parent
            name: composer.mode === "edit" ? "check" : "arrow"
            size: 22
            color: composer.ready ? Theme.accentInk : "#6a6c72"
        }
        MouseArea {
            anchors.fill: parent
            enabled: composer.ready
            onClicked: composer.send(field.text)
        }
    }
}
