import QtQuick
import Wild.Ui

// The composer row from the Conversation board: + button, a 46 point field
// with a #c58ee0 caret, and the send button that lights up with the accent
// once there is something to send (Proto.dc.html sendStyle).
Item {
    id: composer
    property alias text: field.text
    property bool canSend: true
    property string placeholder: qsTr("Message")
    signal send(string text)
    signal attach()

    readonly property bool ready: canSend && field.text.trim().length > 0

    height: Theme.u(8 + 46 + 10)

    Rectangle {
        id: plus
        x: Theme.u(12)
        width: Theme.u(44)
        height: width
        anchors.verticalCenter: box.verticalCenter
        radius: Theme.cornerFor(width)
        color: Theme.surface2
        opacity: 0.4
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Add attachment")
        // Picture messages need MMS, which is not set up; the button stays
        // visible and quiet rather than opening a picker that cannot send.
        Icon {
            anchors.centerIn: parent
            name: "plus"
            size: 22
            }
    }

    Rectangle {
        id: box
        anchors.left: plus.right
        anchors.leftMargin: Theme.u(10)
        anchors.right: sendButton.left
        anchors.rightMargin: Theme.u(10)
        y: Theme.u(8)
        height: Math.max(Theme.u(46), field.contentHeight + Theme.u(22))
        radius: Theme.u(14)
        color: Theme.card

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
        Accessible.name: qsTr("Send")

        Rectangle {
            anchors.fill: parent
            radius: Theme.cornerFor(width)
            color: Theme.surface2
        }
        AccentFill {
            anchors.fill: parent
            opacity: composer.ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }
        }
        Icon {
            anchors.centerIn: parent
            name: "arrow"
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
