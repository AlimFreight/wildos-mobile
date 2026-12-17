import QtQuick
import Wild.Ui
import WildChat.Backend

// One message: the date stamp when time has passed, the sender in groups,
// a photo or video, then the bubble (what it answers, a voice message, a
// file, the text), reactions under it, and a quiet line for edits, reads
// and failures.
Item {
    id: row
    required property int index
    required property var messageId
    required property bool outgoing
    required property string kind
    required property string text
    required property string stamp
    required property string time
    required property string sender
    required property int senderTone
    required property bool edited
    required property string sendState
    required property var replyId
    required property string replyName
    required property string replyText
    required property var reactions
    required property url mediaUrl
    required property string thumbUrl
    required property int mediaWidth
    required property int mediaHeight
    required property int duration
    required property int fileId
    required property string fileName
    required property string fileSize
    required property url fileUrl
    required property real progress
    required property var waveform
    required property bool listened
    property real listWidth: width
    property string chatKind

    signal longPressed(var row)
    signal replyTapped(var id)
    signal mediaTapped(url url, bool video, string thumb, int fileId)
    signal linkTapped(string url)
    signal react(var id, string emoji)
    signal visibleIncoming(var id)
    signal retry(var id)
    signal heard(var id)

    readonly property real maxWidth: (listWidth - Theme.u(28)) * 0.76 + Theme.u(32)
    readonly property bool hasMedia: kind === "photo" || kind === "video" || kind === "sticker"
    readonly property bool hasBubble: text.length > 0 || kind === "voice" || kind === "file" || replyName.length > 0
    readonly property real side: Theme.u(14)

    height: content.height
    Component.onCompleted: if (!outgoing) visibleIncoming(messageId)

    Column {
        id: content
        width: parent.width
        spacing: Theme.u(6)

        Label {
            visible: row.stamp.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: Theme.u(4)
            bottomPadding: Theme.u(4)
            text: row.stamp
            size: 12
            color: Theme.textSecondary
        }

        // Group joins and other events: a centred line, no bubble.
        Label {
            visible: row.kind === "service"
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, parent.width - Theme.u(60))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.StyledText
            text: row.text
            size: 13
            color: Theme.textSecondary
        }

        Label {
            visible: row.sender.length > 0 && row.kind !== "service"
            x: row.side + Theme.u(12)
            text: row.sender
            size: 13
            weight: 600
            color: ["#ffb37a", "#7cb8ff", "#ffd76e", "#86ecd9", "#b18cff", "#9be7a0"][row.senderTone]
        }

        Item {
            id: media
            visible: row.hasMedia
            readonly property real aspect: row.mediaWidth > 0 && row.mediaHeight > 0 ? row.mediaWidth / row.mediaHeight : 4 / 3
            readonly property real boxWidth: row.kind === "sticker" ? Theme.u(160) : Math.min(row.maxWidth, Theme.u(260))
            width: boxWidth
            height: visible ? Math.min(Theme.u(340), Math.max(Theme.u(120), boxWidth / aspect)) : 0
            x: row.outgoing ? parent.width - width - row.side : row.side

            RoundedImage {
                id: blur
                anchors.fill: parent
                radius: row.kind === "sticker" ? 0 : Theme.u(22)
                source: row.thumbUrl
                visible: picture.status !== Image.Ready && row.thumbUrl.length > 0
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.u(22)
                color: Theme.surface2
                visible: picture.status !== Image.Ready && !blur.visible && row.kind !== "sticker"
            }
            RoundedImage {
                id: picture
                anchors.fill: parent
                radius: row.kind === "sticker" ? 0 : Theme.u(22)
                fillMode: row.kind === "sticker" ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                source: row.mediaUrl
                sourceSize.width: width * 2
            }
            Rectangle {
                visible: row.kind === "video"
                anchors.centerIn: parent
                width: Theme.u(52)
                height: width
                radius: width / 2
                color: Qt.rgba(0, 0, 0, 0.5)
                Icon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: Theme.u(2)
                    size: 24
                    filled: true
                    color: "white"
                    path: "M7 4.5v15l12-7.5z"
                }
            }
            Rectangle {
                visible: row.kind === "video" && row.duration > 0
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Theme.u(10)
                width: dur.implicitWidth + Theme.u(14)
                height: Theme.u(24)
                radius: Theme.u(8)
                color: Qt.rgba(0, 0, 0, 0.55)
                Label {
                    id: dur
                    anchors.centerIn: parent
                    text: Math.floor(row.duration / 60) + ":" + String(row.duration % 60).padStart(2, "0")
                    size: 12
                    weight: 600
                }
            }
            Pressable {
                anchors.fill: parent
                radius: Theme.u(22)
                onClicked: {
                    if (row.kind === "video") row.mediaTapped(row.fileUrl, true, row.mediaUrl.toString(), row.fileId)
                    else if (row.kind === "photo") row.mediaTapped(row.mediaUrl, false, row.thumbUrl, 0)
                    if (row.kind === "video" && row.fileUrl.toString().length === 0) Telegram.download(row.fileId, 32)
                }
                onPressAndHold: row.longPressed(row)
            }
            Accessible.role: Accessible.Graphic
            Accessible.name: row.kind === "video" ? qsTr("Video") : qsTr("Photo")
        }

        Bubble {
            id: bubble
            visible: row.hasBubble && row.kind !== "service"
            outgoing: row.outgoing
            animateIn: row.index < 2
            width: Math.min(row.maxWidth, natural + 2 * padX)
            height: visible ? implicitHeight : 0
            x: row.outgoing ? parent.width - width - row.side : row.side
            opacity: row.sendState === "sending" ? 0.7 : 1
            readonly property real natural: Math.max(body.visible ? body.implicitWidth : 0,
                                                     quote.visible ? quote.natural : 0,
                                                     voice.visible ? Theme.u(220) : 0,
                                                     file.visible ? Theme.u(230) : 0)

            // What this answers: a bar and two lines; tap to go to it.
            Item {
                id: quote
                visible: row.replyName.length > 0
                width: parent.width
                height: visible ? quoteText.height : 0
                readonly property real natural: Math.min(row.maxWidth - Theme.u(32), Math.max(qName.implicitWidth, qBody.implicitWidth) + Theme.u(12))
                Rectangle {
                    width: Theme.u(3)
                    height: parent.height
                    radius: width / 2
                    color: row.outgoing ? Theme.accentInk : Theme.accent
                    opacity: row.outgoing ? 0.55 : 1
                }
                Column {
                    id: quoteText
                    x: Theme.u(10)
                    width: parent.width - x
                    Label {
                        id: qName
                        font.family: Theme.fontUi
                        width: parent.width
                        text: row.replyName
                        size: 13
                        weight: 600
                        elide: Text.ElideRight
                        color: row.outgoing ? Theme.accentInk : Theme.accent
                    }
                    Label {
                        id: qBody
                        font.family: Theme.fontUi
                        width: parent.width
                        text: row.replyText
                        size: 14
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        color: row.outgoing ? Theme.accentInk : Theme.textSecondary
                        opacity: row.outgoing ? 0.75 : 1
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: row.replyTapped(row.replyId) }
            }

            VoicePlayer {
                id: voice
                visible: row.kind === "voice"
                width: parent.width
                outgoing: row.outgoing
                fileId: row.fileId
                fileUrl: row.fileUrl
                duration: row.duration
                waveform: row.waveform
                unheard: !row.listened
                onStartedPlaying: row.heard(row.messageId)
            }

            Item {
                id: file
                visible: row.kind === "file"
                width: parent.width
                height: visible ? Theme.u(48) : 0
                Rectangle {
                    id: fileIcon
                    width: Theme.u(44)
                    height: width
                    radius: Theme.u(14)
                    color: row.outgoing ? Qt.rgba(0.08, 0.09, 0.1, 0.12) : Theme.surface3
                    anchors.verticalCenter: parent.verticalCenter
                    Icon {
                        anchors.centerIn: parent
                        size: 22
                        color: row.outgoing ? Theme.accentInk : Theme.textPrimary
                        name: row.fileUrl.toString().length > 0 ? "folder" : "download"
                    }
                    Rectangle {
                        visible: row.progress >= 0
                        anchors.bottom: parent.bottom
                        height: Theme.u(3)
                        width: parent.width * Math.max(0, row.progress)
                        color: row.outgoing ? Theme.accentInk : Theme.accent
                    }
                }
                Column {
                    anchors.left: fileIcon.right
                    anchors.leftMargin: Theme.u(10)
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        width: parent.width
                        text: row.fileName
                        size: 15
                        weight: 600
                        elide: Text.ElideMiddle
                        color: row.outgoing ? Theme.accentInk : Theme.textPrimary
                    }
                    Label {
                        width: parent.width
                        text: row.progress >= 0 ? qsTr("Downloading, %1%").arg(Math.round(row.progress * 100))
                            : row.fileUrl.toString().length > 0 ? row.fileSize + ". " + qsTr("Hold to save") : row.fileSize
                        size: 13
                        color: row.outgoing ? Theme.accentInk : Theme.textSecondary
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: if (row.fileUrl.toString().length === 0) Telegram.download(row.fileId, 32)
                               else if (row.progress >= 0) Telegram.cancelDownload(row.fileId)
                    onPressAndHold: row.longPressed(row)
                }
            }

            Text {
                id: body
                visible: row.text.length > 0
                width: Math.min(implicitWidth, row.maxWidth - Theme.u(32))
                text: row.text
                textFormat: Text.StyledText
                color: row.outgoing ? Theme.accentInk : Theme.textPrimary
                linkColor: row.outgoing ? Theme.accentInk : Theme.accent
                // Emoji draw in colour through the system's fallback (wildos-mobile-base fonts).
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(16)
                lineHeight: Theme.fs(22)
                lineHeightMode: Text.FixedHeight
                wrapMode: Text.Wrap
                onLinkActivated: (link) => row.linkTapped(link)
            }

            MouseArea {
                parent: bubble
                anchors.fill: parent
                z: -1
                onPressAndHold: row.longPressed(row)
                onDoubleClicked: row.react(row.messageId, "❤️")
            }
        }

        Flow {
            id: chips
            visible: row.reactions.length > 0
            // Fixed, so the list knows the row's height when it places it.
            height: visible ? Theme.u(32) : 0
            width: Math.min(parent.width - 2 * row.side, row.maxWidth)
            x: row.outgoing ? parent.width - width - row.side : row.side
            layoutDirection: row.outgoing ? Qt.RightToLeft : Qt.LeftToRight
            spacing: Theme.u(6)
            Repeater {
                model: row.reactions
                Rectangle {
                    required property var modelData
                    width: chipRow.width + Theme.u(18)
                    height: Theme.u(32)
                    radius: Theme.u(10)
                    color: modelData.chosen ? Qt.rgba(197 / 255, 142 / 255, 224 / 255, 0.22) : Theme.surface2
                    border.color: modelData.chosen ? Theme.accent : Theme.border
                    border.width: 1
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: Theme.u(5)
                        Text { text: modelData.emoji; font.family: "Noto Color Emoji"; font.pixelSize: Theme.fs(15); anchors.verticalCenter: parent.verticalCenter }
                        Label { text: modelData.count; size: 13; weight: 600; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(6)
                        onClicked: row.react(row.messageId, modelData.emoji)
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.emoji + " " + modelData.count
                }
            }
        }

        Label {
            id: note
            readonly property string say: row.sendState === "failed" ? qsTr("Not sent. Tap to try again")
                : row.sendState === "sending" ? qsTr("Sending")
                : [row.edited ? qsTr("Edited") : "", row.outgoing && row.index === 0 && row.sendState === "read" ? qsTr("Read") : ""].filter(s => s.length > 0).join(" · ")
            visible: say.length > 0 && row.kind !== "service"
            anchors.right: row.outgoing ? parent.right : undefined
            anchors.rightMargin: row.side + Theme.u(4)
            x: row.outgoing ? 0 : row.side + Theme.u(4)
            text: say
            size: 12
            color: row.sendState === "failed" ? Theme.textDestructive : Theme.textSecondary
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(12)
                enabled: row.sendState === "failed"
                onClicked: row.retry(row.messageId)
            }
        }
    }
}
