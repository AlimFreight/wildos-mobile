import QtQuick
import Wild.Ui
import WildMessages.Backend

// The Conversation board: back, who, call; messages from the bottom up;
// the composer. The keyboard is the system one and pushes this up.
Item {
    id: page
    property var app
    property Item pageStack
    property int thread: -1
    property var attachments: []
    property alias draft: composer.text

    readonly property string who: Store.name(thread)
    readonly property string number: Store.number(thread)

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    MessageModel {
        id: messages
        thread: page.thread
        onCountChanged: Store.markRead(page.thread)
    }

    Item {
        id: header
        y: Theme.topInset
        width: parent.width
        height: Theme.u(12 + 44 + 12) + 1

        RoundButton {
            id: back
            x: Theme.u(16)
            y: Theme.u(12)
            icon: "back"
            onClicked: page.pageStack.pop()
        }
        Avatar {
            id: avatar
            anchors.left: back.right
            anchors.leftMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            name: page.who
            tone: Platform.demo ? ["Sam", "Ana", "Jo", "Team catch-up"].indexOf(page.who) : -1
            size: 40
            textSize: 16
        }
        Column {
            anchors.left: avatar.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: call.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: back.verticalCenter
            Label {
                width: parent.width
                text: page.who
                size: 17
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                // Text messages travel through the mobile network as they
                // are; this never claims encryption it does not have.
                text: qsTr("Text message")
                size: 13
                color: Theme.textSecondary
            }
        }
        RoundButton {
            id: call
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            y: Theme.u(12)
            icon: "none"
            iconSize: 0
            Accessible.name: qsTr("Call %1").arg(page.who)
            Icon {
                anchors.centerIn: parent
                path: "M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z"
                size: 20
            }
            onClicked: Qt.openUrlExternally("tel:" + page.number)
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.surface2
        }
    }

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: bottomArea.top
        clip: true
        verticalLayoutDirection: ListView.BottomToTop
        topMargin: Theme.u(14)
        bottomMargin: Theme.u(14)
        spacing: Theme.u(8)
        model: messages
        header: Item {
            width: list.width
            height: typing.visible ? typing.height + Theme.u(8) : 0
            Rectangle {
                id: typing
                visible: Texts.typingThread === page.thread && page.thread >= 0
                x: Theme.u(14)
                width: dots.width + Theme.u(32)
                height: Theme.u(13 * 2 + 7)
                radius: Theme.u(22)
                bottomLeftRadius: Theme.u(8)
                color: Theme.surface2
                Row {
                    id: dots
                    anchors.centerIn: parent
                    spacing: Theme.u(5)
                    Repeater {
                        model: 3
                        Rectangle {
                            id: dot
                            required property int index
                            width: Theme.u(7)
                            height: width
                            radius: width / 2
                            color: "#9a9ca2"
                            opacity: 0.5
                            // m-dots: each rises 4 points in turn, every 1.2 s.
                            SequentialAnimation on y {
                                running: typing.visible && !Theme.reducedMotion
                                loops: Animation.Infinite
                                PauseAnimation { duration: dot.index * 150 }
                                NumberAnimation { to: -Theme.u(4); duration: 360; easing.type: Easing.InOutQuad }
                                NumberAnimation { to: 0; duration: 360; easing.type: Easing.InOutQuad }
                                PauseAnimation { duration: 480 - dot.index * 150 }
                            }
                            SequentialAnimation on opacity {
                                running: typing.visible && !Theme.reducedMotion
                                loops: Animation.Infinite
                                PauseAnimation { duration: dot.index * 150 }
                                NumberAnimation { to: 1; duration: 360 }
                                NumberAnimation { to: 0.5; duration: 360 }
                                PauseAnimation { duration: 480 - dot.index * 150 }
                            }
                        }
                    }
                }
            }
        }
        delegate: Item {
            id: row
            required property int index
            required property string body
            required property bool outgoing
            required property string sendState
            required property string stamp
            required property int messageId
            readonly property var msg: ({ body: body, outgoing: outgoing, state: sendState, stamp: stamp, id: messageId })
            width: list.width
            height: content.height

            Column {
                id: content
                width: parent.width
                spacing: Theme.u(8)
                Label {
                    visible: row.msg.stamp.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    topPadding: Theme.u(4)
                    bottomPadding: Theme.u(4)
                    text: row.msg.stamp
                    size: 12
                    color: Theme.textSecondary
                }
                Bubble {
                    x: row.msg.outgoing ? parent.width - width - Theme.u(14) : Theme.u(14)
                    text: row.msg.body
                    outgoing: row.msg.outgoing
                    // CSS max-width 76% applies to the text box, inside the padding.
                    maxWidth: (list.width - Theme.u(28)) * 0.76 + Theme.u(32)
                    animateIn: row.index < 3
                    opacity: row.msg.state === "sending" ? 0.7 : 1
                }
                Label {
                    visible: row.msg.outgoing && (row.msg.state === "failed" || row.msg.state === "sending")
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(18)
                    text: row.msg.state === "failed" ? qsTr("Not sent. Tap to try again") : qsTr("Sending")
                    size: 12
                    color: row.msg.state === "failed" ? Theme.textDestructive : Theme.textSecondary
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(12)
                        enabled: row.msg.state === "failed"
                        onClicked: Texts.retry(row.msg.id)
                    }
                }
            }
        }
    }

    Column {
        id: bottomArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset

        // Why texts cannot go out right now, said plainly.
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
            id: composer
            width: parent.width
            canSend: (Modem.ready || Platform.demo) && page.attachments.length === 0
            onSend: (text) => {
                if (Texts.send(page.thread, text)) composer.text = ""
            }
        }
    }
}
