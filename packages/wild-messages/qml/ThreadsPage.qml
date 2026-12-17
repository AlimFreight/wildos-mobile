import QtQuick
import Wild.Ui
import WildMessages.Backend

// The conversation list from Proto.dc.html: title with the gradient New
// message button, a search pill, then one row per conversation.
Item {
    id: page
    property var app
    property Item pageStack

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        width: parent.width
        y: Theme.topInset + Theme.u(56 - 34 + 8)
        height: Theme.u(44)

        Label {
            x: Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Messages")
            size: 34
            weight: 600
            tracking: -0.015
            Accessible.role: Accessible.Heading
        }
        Item {
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(20)
            width: Theme.u(44)
            height: width
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("New message")
            AccentFill { anchors.fill: parent }
            Icon {
                anchors.centerIn: parent
                name: "plus"
                size: 22
                color: Theme.accentInk
            }
            Pressable {
                anchors.fill: parent
                radius: Theme.cornerFor(width)
                onClicked: page.pageStack.push(page.app.newMessagePage, { attachments: [] })
            }
        }
    }

    Rectangle {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(14)
        height: Theme.u(50)
        radius: Theme.u(14)
        color: Theme.card
        Icon {
            id: glass
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: Theme.textSecondary
        }
        TextInput {
            id: query
            anchors.left: glass.right
            anchors.leftMargin: Theme.u(10)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
            selectionColor: Theme.selection
            onTextChanged: Threads.filter = text
            Label {
                visible: query.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search messages")
                size: 16
                color: Theme.textSecondary
            }
        }
    }

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: search.bottom
        anchors.topMargin: Theme.u(6)
        anchors.bottom: parent.bottom
        clip: true
        model: Threads
        delegate: Item {
            id: row
            required property int threadId
            required property string name
            required property string last
            required property string time
            required property int unread
            width: list.width
            height: Math.max(Theme.u(76), texts.height + Theme.u(28))
            Accessible.role: Accessible.Button
            Accessible.name: name + ", " + last

            Avatar {
                id: avatar
                x: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                name: row.name
                tone: Platform.demo ? ["Sam", "Ana", "Jo", "Team catch-up"].indexOf(row.name) : -1
                size: 52
            }
            Column {
                id: texts
                anchors.left: avatar.right
                anchors.leftMargin: Theme.u(14)
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(3)
                Item {
                    width: parent.width
                    height: nameLabel.height
                    Label {
                        id: nameLabel
                        width: parent.width - timeLabel.width - Theme.u(8)
                        text: row.name
                        size: 17
                        weight: 600
                        elide: Text.ElideRight
                    }
                    Label {
                        id: timeLabel
                        anchors.right: parent.right
                        anchors.baseline: nameLabel.baseline
                        text: row.time
                        size: 13
                        color: row.unread > 0 ? Theme.accent : Theme.textSecondary
                    }
                }
                Label {
                    width: parent.width
                    text: row.last
                    size: 15
                    color: row.unread > 0 ? Theme.textPrimary : Theme.textSecondary
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
            Rectangle {
                anchors.left: texts.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.surface2
            }
            Pressable {
                anchors.fill: parent
                onClicked: page.app.openThread(row.threadId)
            }
        }
    }

    Column {
        visible: list.count === 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: search.bottom
        anchors.topMargin: Theme.u(120)
        width: parent.width - Theme.u(80)
        spacing: Theme.u(8)
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: query.text.length > 0 ? qsTr("No messages match") : qsTr("No conversations yet")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: query.text.length === 0
            text: Modem.ready || Platform.demo ? qsTr("Texts you send and receive are kept on this phone.")
                : Modem.status + ". " + qsTr("Texts need a mobile network.")
            size: 15
            color: Theme.textSecondary
        }
    }
}
