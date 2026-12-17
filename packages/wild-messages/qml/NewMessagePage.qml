import QtQuick
import Wild.Ui
import WildMessages.Backend

// A new conversation: who to text, then the composer.
Item {
    id: page
    property var app
    property Item pageStack
    property var attachments: []

    readonly property string number: to.text.replace(/[^0-9+*#]/g, "")

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    PageHeader {
        id: header
        y: Theme.topInset
        width: parent.width
        title: qsTr("New message")
        style: "title"
        showBack: true
        onBack: page.pageStack.pop()
    }

    Rectangle {
        id: toBox
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(12)
        height: Theme.u(50)
        radius: Theme.u(14)
        color: Theme.card
        Label {
            id: toLabel
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("To")
            size: 16
            color: Theme.textSecondary
        }
        TextInput {
            id: to
            anchors.left: toLabel.right
            anchors.leftMargin: Theme.u(10)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(17)
            inputMethodHints: Qt.ImhDialableCharactersOnly
            selectionColor: Theme.selection
            focus: true
            Label {
                visible: to.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Phone number")
                size: 17
                color: Theme.textSecondary
            }
        }
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset

        Label {
            visible: !Modem.ready && !Platform.demo
            x: Theme.u(16)
            width: parent.width - 2 * x
            bottomPadding: Theme.u(4)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: Modem.status + ". " + qsTr("Texts cannot be sent.")
            size: 13
            color: Theme.textSecondary
        }
        AttachmentStrip {
            x: Theme.u(12)
            width: parent.width - 2 * x
            attachments: page.attachments
            onRemove: (i) => {
                const a = page.attachments.slice()
                a.splice(i, 1)
                page.attachments = a
            }
        }
        Composer {
            width: parent.width
            canSend: (Modem.ready || Platform.demo) && page.number.length > 2 && page.attachments.length === 0
            onSend: (text) => {
                const thread = Store.threadFor(page.number)
                if (Texts.send(thread, text)) {
                    page.pageStack.pop()
                    page.app.openThread(thread)
                }
            }
        }
    }
}
