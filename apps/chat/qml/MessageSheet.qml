import QtQuick
import Wild.Ui
import Wild.Platform
import WildChat.Backend

// Long press on a message: a row of reactions, then what can be done with
// it. TDLib says what is allowed (edit within its time, delete for everyone
// only where the chat permits).
Item {
    id: menu
    property var model
    property var row: null
    property var props: ({})
    property bool open: false
    property bool confirmDelete: false
    signal reply(var id, string name, string text)
    signal edit(var id, string text)
    signal saved(string name)
    property url saving

    // Saving goes through the platform's picker: the person chooses where,
    // and the app writes only that one file.
    FilePicker {
        id: savePicker
        onPicked: (urls, names) => {
            menu.saved(Gallery.copyTo(menu.saving, urls[0]) ? names[0] : "")
            savePicker.release()
        }
        onFailed: (error) => { if (error !== "cancelled") menu.saved("") }
    }
    signal copied()

    function show(r) {
        Qt.inputMethod.hide()
        row = r
        props = ({})
        confirmDelete = false
        model.askProperties(r.messageId)
        open = true
    }
    function close() { open = false }

    Connections {
        target: menu.model
        function onPropertiesReady(id, p) { if (menu.row && id === menu.row.messageId) menu.props = p }
    }

    visible: open || scrim.opacity > 0
    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: menu.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: menu.open; onClicked: menu.close() }
    }

    TextEdit { id: clip; visible: false }

    Sheet {
        id: sheet
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: content.height + Theme.u(48) + Theme.bottomInset
        open: menu.open
        onClosed: menu.close()

        Column {
            id: content
            width: parent.width
            spacing: Theme.u(12)

            Row {
                visible: (menu.props.reactions || []).length > 0 && !menu.confirmDelete
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.u(8)
                Repeater {
                    model: menu.props.reactions || []
                    Rectangle {
                        required property string modelData
                        width: Theme.u(48)
                        height: width
                        radius: width / 2
                        color: Theme.surface2
                        border.color: Theme.border
                        border.width: 1
                        Text { anchors.centerIn: parent; text: modelData; font.family: "Noto Color Emoji"; font.pixelSize: Theme.fs(22) }
                        Pressable {
                            anchors.fill: parent
                            radius: width / 2
                            onClicked: { menu.model.react(menu.row.messageId, modelData); menu.close() }
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("React with %1").arg(modelData)
                    }
                }
            }

            ListGroup {
                visible: !menu.confirmDelete
                width: parent.width
                ListRow {
                    visible: menu.props.canReply === true
                    title: qsTr("Reply")
                    iconStyle: "none"
                    chevron: false
                    onClicked: {
                        menu.reply(menu.row.messageId, menu.row.outgoing ? qsTr("yourself") : (menu.row.sender.length > 0 ? menu.row.sender : Telegram.chatTitle(menu.model.chatId)),
                                   menu.model.plainText(menu.row.messageId) || ({ photo: qsTr("Photo"), video: qsTr("Video"), voice: qsTr("Voice message"), file: menu.row.fileName, sticker: qsTr("Sticker") })[menu.row.kind] || qsTr("Message"))
                        menu.close()
                    }
                }
                ListRow {
                    visible: menu.model && menu.row !== null && menu.model.plainText(menu.row.messageId).length > 0 && menu.props.canCopy !== false
                    title: qsTr("Copy text")
                    iconStyle: "none"
                    chevron: false
                    onClicked: {
                        clip.text = menu.model.plainText(menu.row.messageId)
                        clip.selectAll()
                        clip.copy()
                        menu.copied()
                        menu.close()
                    }
                }
                ListRow {
                    visible: menu.props.canEdit === true
                    title: qsTr("Edit")
                    iconStyle: "none"
                    chevron: false
                    onClicked: { menu.edit(menu.row.messageId, menu.model.plainText(menu.row.messageId)); menu.close() }
                }
                ListRow {
                    readonly property url target: menu.row ? (menu.row.kind === "photo" ? menu.row.mediaUrl : menu.row.fileUrl) : ""
                    visible: target.toString().length > 0
                    title: qsTr("Save to phone")
                    iconStyle: "none"
                    chevron: false
                    onClicked: {
                        menu.saving = target
                        const name = menu.row.fileName.length > 0 ? menu.row.fileName
                                   : (menu.row.kind === "photo" ? "photo.jpg" : menu.row.kind === "video" ? "video.mp4" : "voice.ogg")
                        menu.close()
                        savePicker.open({ mode: "save", name: name })
                    }
                }
                ListRow {
                    visible: menu.props.canDeleteForAll === true || menu.props.canDeleteForMe === true
                    title: qsTr("Delete")
                    titleColor: Theme.textDestructive
                    iconStyle: "none"
                    chevron: false
                    onClicked: menu.confirmDelete = true
                }
            }

            Column {
                visible: menu.confirmDelete
                width: parent.width
                spacing: Theme.u(10)
                Label {
                    width: parent.width
                    text: qsTr("Delete this message?")
                    size: 20
                    weight: 600
                }
                Button {
                    visible: menu.props.canDeleteForAll === true
                    width: parent.width
                    text: Telegram.chatKind(menu.model ? menu.model.chatId : 0) === "private" || Telegram.chatKind(menu.model ? menu.model.chatId : 0) === "secret"
                          ? qsTr("Delete for both of you") : qsTr("Delete for everyone")
                    style: "destructive"
                    size: "medium"
                    onClicked: { menu.model.remove(menu.row.messageId, true); menu.close() }
                }
                Button {
                    visible: menu.props.canDeleteForMe === true
                    width: parent.width
                    text: qsTr("Delete for me")
                    style: "secondary"
                    size: "medium"
                    onClicked: { menu.model.remove(menu.row.messageId, false); menu.close() }
                }
                Button {
                    width: parent.width
                    text: qsTr("Keep it")
                    style: "secondary"
                    size: "medium"
                    onClicked: menu.close()
                }
            }
        }
    }
}
