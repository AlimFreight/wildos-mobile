import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt
import "MediaIcons.js" as MI

// One song, album, artist or playlist in a list. Songs get the playing
// mark, the offline mark and a "more" button with the song's actions.
MediaRow {
    id: row
    property var item
    property var app
    property bool showCover: true
    property int number: 0

    readonly property bool isTrack: item.kind === "track"
    readonly property bool isCurrent: isTrack && app.current !== null && app.current.id === item.id

    round: item.kind === "artist"
    coverSize: 52
    thumb: item.thumb || ""
    leadingText: !showCover && number > 0 ? String(number) : ""
    current: isCurrent
    title: item.title
    subtitle: {
        switch (item.kind) {
        case "track": return Fmt.join([item.video ? qsTr("Video") : "", item.artistName, showCover ? item.albumName : ""])
        case "album": return Fmt.join([item.type === "Single" ? qsTr("Single") : item.type === "Ep" ? qsTr("EP") : qsTr("Album"), item.artistName, item.year])
        case "artist": return qsTr("Artist")
        case "mplaylist": return Fmt.join([qsTr("Playlist"), item.channelName])
        }
        return ""
    }
    onPressAndHold: if (isTrack) app.showActions(item)

    Icon {
        visible: row.isTrack && row.app.offlineFile(row.item.id).length > 0
        anchors.verticalCenter: parent.verticalCenter
        name: "download"
        size: 16
        color: Theme.textSecondary
    }
    Label {
        visible: row.isTrack && !!row.item.duration
        anchors.verticalCenter: parent.verticalCenter
        text: Fmt.duration(row.item.duration)
        size: 14
        color: Theme.textSecondary
    }
    IconButton {
        visible: row.isTrack
        path: MI.more
        stroke: 3
        label: qsTr("More for %1").arg(row.item.title)
        onClicked: row.app.showActions(row.item)
    }
}
