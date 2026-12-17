import QtQuick
import QtQuick.Shapes
import Wild.Ui
import Zignal

// A message bubble from the Conversation board: 22 point corners with the
// tail corner at 8. Sent: the accent gradient with dark text. Received:
// #1d1f21 with white text. Adds what Signal messages carry: a quoted reply,
// pictures, reactions under the corner, and edited or deleted.
Item {
    id: bubble
    property var msg: ({})
    property string senderName
    property string quoteName
    property real maxWidth: 300
    property bool animateIn: true
    property string imagePath
    signal longPressed()
    signal attachmentTapped(int index)

    readonly property bool outgoing: msg.outgoing === true
    readonly property bool deleted: msg.deleted === true
    readonly property var attachments: deleted ? [] : (msg.attachments || [])
    readonly property bool hasImage: attachments.length > 0 && (attachments[0].contentType || "").indexOf("image/") === 0
    readonly property string bodyText: deleted ? qsTr("This message was deleted") : (msg.body || "")
    readonly property color fg: outgoing && !deleted ? Theme.accentInk : Theme.textPrimary
    readonly property real inner: Math.max(quoteBox.visible ? quoteBox.implicitWidth : 0,
                                           body.visible ? body.implicitWidth : 0,
                                           files.visible ? Theme.u(200) : 0,
                                           sender.visible ? sender.implicitWidth : 0,
                                           picture.visible ? Theme.u(220) : 0)

    width: Math.min(maxWidth, inner + Theme.u(32))
    height: shape.height + (reactions.visible ? reactions.height - Theme.u(6) : 0)

    Item {
        id: shape
        width: parent.width
        height: content.height + Theme.u(22)

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: bubble.deleted ? Theme.border : "transparent"
                strokeWidth: bubble.deleted ? 1 : 0
                fillColor: bubble.deleted ? "transparent" : bubble.outgoing ? Theme.accent : Theme.surface2
                PathRectangle {
                    width: shape.width
                    height: shape.height
                    radius: Theme.u(22)
                    bottomRightRadius: bubble.outgoing ? Theme.u(8) : Theme.u(22)
                    bottomLeftRadius: bubble.outgoing ? Theme.u(22) : Theme.u(8)
                }
            }
        }

        Column {
            id: content
            x: Theme.u(16)
            y: Theme.u(11)
            width: bubble.width - Theme.u(32)
            spacing: Theme.u(6)

            Label {
                id: sender
                visible: bubble.senderName.length > 0 && !bubble.outgoing
                text: bubble.senderName
                size: 13
                weight: 600
                color: Theme.accent
            }

            Rectangle {
                id: quoteBox
                visible: !bubble.deleted && bubble.msg.quote !== undefined && bubble.msg.quote !== null
                width: parent.width
                implicitWidth: Math.min(bubble.maxWidth - Theme.u(32), quoteCol.implicitWidth + Theme.u(22))
                height: quoteCol.height + Theme.u(14)
                radius: Theme.u(12)
                color: bubble.outgoing ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                Rectangle {
                    width: Theme.u(3)
                    height: parent.height - Theme.u(14)
                    x: Theme.u(8)
                    y: Theme.u(7)
                    radius: width / 2
                    color: bubble.outgoing ? Theme.accentInk : Theme.accent
                    opacity: 0.6
                }
                Column {
                    id: quoteCol
                    x: Theme.u(18)
                    y: Theme.u(7)
                    width: parent.width - Theme.u(26)
                    Label {
                        text: bubble.quoteName
                        size: 13
                        weight: 600
                        color: bubble.fg
                    }
                    Label {
                        width: parent.width
                        text: quoteBox.visible ? (bubble.msg.quote.body || qsTr("Attachment")) : ""
                        size: 14
                        color: bubble.fg
                        opacity: 0.8
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                    }
                }
            }

            Rectangle {
                id: picture
                visible: bubble.hasImage
                width: parent.width
                height: visible ? Math.min(Theme.u(300), width * imageRatio) : 0
                readonly property real imageRatio: {
                    const a = bubble.attachments[0]
                    return a && a.width && a.height ? a.height / a.width : 0.75
                }
                radius: Theme.u(14)
                color: Qt.rgba(0, 0, 0, 0.2)
                clip: true
                Image {
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectCrop
                    source: bubble.imagePath.length > 0 ? Shell.fileUrl(bubble.imagePath) : ""
                    asynchronous: true
                    sourceSize.width: width * 2
                }
                Label {
                    anchors.centerIn: parent
                    visible: bubble.imagePath.length === 0
                    text: qsTr("Tap to load")
                    size: 13
                    color: Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: bubble.attachmentTapped(0)
                    onPressAndHold: bubble.longPressed()
                }
            }

            Column {
                id: files
                visible: bubble.attachments.length > (bubble.hasImage ? 1 : 0)
                width: parent.width
                spacing: Theme.u(4)
                Repeater {
                    model: bubble.attachments.slice(bubble.hasImage ? 1 : 0)
                    delegate: Row {
                        required property var modelData
                        spacing: Theme.u(8)
                        Icon {
                            name: (modelData.contentType || "").indexOf("audio/") === 0 ? "microphone"
                                : (modelData.contentType || "").indexOf("video/") === 0 ? "camera" : "download"
                            size: 18
                            color: bubble.fg
                        }
                        Label {
                            text: (modelData.contentType || "").indexOf("audio/") === 0 ? qsTr("Voice note")
                                : (modelData.fileName || modelData.contentType || qsTr("File"))
                            size: 15
                            color: bubble.fg
                            elide: Text.ElideMiddle
                            width: files.width - Theme.u(26)
                        }
                        TapHandler { onTapped: bubble.attachmentTapped(modelData.index) }
                    }
                }
            }

            Text {
                id: body
                visible: text.length > 0
                width: Math.min(implicitWidth, bubble.maxWidth - Theme.u(32))
                text: bubble.bodyText
                color: bubble.fg
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(bubble.deleted ? 15 : 16)
                font.italic: bubble.deleted
                opacity: bubble.deleted ? 0.7 : 1
                lineHeight: Theme.fs(22)
                lineHeightMode: Text.FixedHeight
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
        }

        MouseArea {
            anchors.fill: parent
            z: -1
            onPressAndHold: bubble.longPressed()
        }
    }

    // Reactions sit on the bubble's lower corner, as in Signal.
    Rectangle {
        id: reactions
        readonly property var list: bubble.msg.reactions || []
        visible: list.length > 0 && !bubble.deleted
        anchors.top: shape.bottom
        anchors.topMargin: -Theme.u(6)
        x: bubble.outgoing ? Theme.u(10) : parent.width - width - Theme.u(10)
        width: reactRow.width + Theme.u(14)
        height: Theme.u(26)
        radius: height / 2
        color: Theme.surface1
        border.color: Theme.bgApp
        border.width: Theme.u(2)
        Row {
            id: reactRow
            anchors.centerIn: parent
            spacing: Theme.u(2)
            Repeater {
                model: {
                    const seen = []
                    for (const r of reactions.list) if (seen.indexOf(r.emoji) < 0) seen.push(r.emoji)
                    return seen.slice(0, 3)
                }
                delegate: Text {
                    required property string modelData
                    text: modelData
                    // Reactions are emoji alone: draw them in the colour font (Qt 6.8 QML
                    // has no font.families to put it after Inter).
                    font.family: "Noto Color Emoji"
                    font.pixelSize: Theme.fs(14)
                }
            }
            Label {
                visible: reactions.list.length > 1
                text: reactions.list.length
                size: 12
                color: Theme.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    // m-pop: up 10 points and from 92%, 450 ms on a slight overshoot.
    transform: Translate { id: rise; y: 0 }
    Component.onCompleted: if (animateIn && !Theme.reducedMotion) pop.start()
    ParallelAnimation {
        id: pop
        NumberAnimation { target: bubble; property: "opacity"; from: 0; to: 1; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: bubble; property: "scale"; from: 0.92; to: 1; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: rise; property: "y"; from: Theme.u(10); to: 0; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
    }
}
