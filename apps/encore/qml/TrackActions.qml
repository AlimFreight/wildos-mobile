import QtQuick
import Wild.Ui
import WildEncore
import "MediaIcons.js" as MI

// What you can do with one song, as a sheet: play next, add to the queue,
// start a radio, like, add to a playlist, keep offline, go to the album or
// artist, share.
Item {
    id: actions
    property var app
    property var track: null
    property bool open: false

    anchors.fill: parent
    visible: open || scrim.opacity > 0

    function run(fn) {
        open = false
        fn()
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: actions.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: actions.open; onClicked: actions.open = false }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(10 + 5 + 16) + head.height + Theme.u(16) + group.height + Theme.u(24) + Theme.bottomInset
        open: actions.open
        onClosed: actions.open = false

        Item {
            id: head
            width: parent.width
            height: Theme.u(56)
            Cover {
                id: art
                width: Theme.u(52)
                height: width
                corner: Theme.u(10)
                source: actions.track ? actions.track.thumb || "" : ""
            }
            Column {
                anchors.left: art.right
                anchors.leftMargin: Theme.u(12)
                anchors.right: parent.right
                anchors.verticalCenter: art.verticalCenter
                Label { width: parent.width; text: actions.track ? actions.track.title : ""; size: 17; weight: 600; elide: Text.ElideRight }
                Label { width: parent.width; text: actions.track ? actions.track.artistName || "" : ""; size: 14; color: Theme.textSecondary; elide: Text.ElideRight }
            }
        }

        ListGroup {
            id: group
            width: parent.width
            readonly property var t: actions.track
            readonly property var app: actions.app
            ListRow {
                title: qsTr("Play next"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "arrow"
                onClicked: actions.run(() => group.app.playNext(group.t))
            }
            ListRow {
                title: qsTr("Add to the queue"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "plus"
                onClicked: actions.run(() => group.app.addToQueue(group.t))
            }
            ListRow {
                title: qsTr("Start radio"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "network"
                onClicked: actions.run(() => group.app.startRadio(group.t))
            }
            ListRow {
                readonly property bool liked: group.t !== null && group.app.isLiked(group.t.id)
                title: liked ? qsTr("Unlike") : qsTr("Like"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "check"
                onClicked: actions.run(() => group.app.toggleLike(group.t))
            }
            ListRow {
                title: qsTr("Add to a playlist"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "folder"
                onClicked: actions.run(() => group.app.askSave(group.t))
            }
            ListRow {
                readonly property bool kept: group.t !== null && group.app.offlineFile(group.t.id).length > 0
                title: kept ? qsTr("Remove from this phone") : qsTr("Keep on this phone"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: kept ? "trash" : "download"
                onClicked: actions.run(() => kept ? group.app.removeOffline(group.t.id) : group.app.keepOffline([group.t]))
            }
            ListRow {
                visible: group.t !== null && !!group.t.albumId
                title: qsTr("Go to the album"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "folder"
                onClicked: actions.run(() => group.app.openAlbum(group.t.albumId))
            }
            ListRow {
                visible: group.t !== null && !!group.t.artistId
                title: qsTr("Go to the artist"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "person"
                onClicked: actions.run(() => group.app.openArtist(group.t.artistId))
            }
            ListRow {
                title: qsTr("Share"); chevron: false; titleWeight: 400
                iconStyle: "plain"; icon: "link"
                onClicked: actions.run(() => group.app.share(group.t))
            }
        }
    }
}
