import QtQuick
import Wild.Ui
import "Fmt.js" as Fmt

// "Save to playlist": the playlists on this phone, and a field to start a
// new one. With no item, it only makes a new playlist. The app provides
// playlists, createPlaylist(title) and addToPlaylist(id, item).
Item {
    id: save
    property var app
    property var video: null
    property bool open: false
    property string noun: qsTr("video")

    anchors.fill: parent
    visible: open || scrim.opacity > 0

    function finish() {
        open = false
        nameField.text = ""
        nameField.input.focus = false
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: save.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: save.open; onClicked: save.finish() }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(parent.height * 0.8, Theme.u(10 + 5 + 16 + 30 + 16 + 56 + 16) + groups.height + Theme.u(24) + Theme.bottomInset)
        open: save.open
        spacing: 16
        onClosed: save.finish()

        Label {
            width: parent.width
            text: save.video ? qsTr("Save to a playlist") : qsTr("New playlist")
            size: 20
            weight: 600
        }

        TextField {
            id: nameField
            width: parent.width
            placeholder: qsTr("New playlist name")
            icon: "plus"
            onAccepted: {
                const title = text.trim()
                if (title.length === 0) return
                const id = save.app.createPlaylist(title)
                if (save.video) save.app.addToPlaylist(id, save.video)
                else save.app.toast(qsTr("Made %1").arg(title))
                save.finish()
            }
        }

        Flickable {
            id: groups
            width: parent.width
            height: Math.min(contentHeight, Theme.u(320))
            contentHeight: list.height
            clip: true
            visible: save.video !== null && save.app.playlists.length > 0
            ListGroup {
                id: list
                width: parent.width
                Repeater {
                    model: save.app ? save.app.playlists : []
                    delegate: ListRow {
                        required property var modelData
                        readonly property bool has: save.video && modelData.items.some(x => x.id === save.video.id)
                        title: modelData.title
                        subtitle: has ? qsTr("Already in this playlist") : Fmt.n(modelData.items.length, qsTr("%1 item"), qsTr("%1 items"))
                        chevron: false
                        icon: has ? "check" : "plus"
                        onClicked: {
                            if (!has) save.app.addToPlaylist(modelData.id, save.video)
                            save.finish()
                        }
                    }
                }
            }
        }
    }
}
