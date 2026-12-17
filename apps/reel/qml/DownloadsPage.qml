import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// Videos saved to the Videos folder: they play with no connection, and
// Photos and Files see them too. Downloads in progress show first.
PlainPage {
    id: page
    property var app
    title: qsTr("Downloads")
    bottomReserve: app.playerReserve
    model: Downloads.active.concat(app.downloads)

    header: Column {
        width: page.list.width
        Label { x: Theme.u(22); text: page.title; size: 22; weight: 600 }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            text: qsTr("Saved in Videos on this phone")
            size: 14
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(12) }
    }

    delegate: MediaRow {
        id: dl
        required property var modelData
        readonly property bool pending: modelData.fraction !== undefined
        width: page.list.width
        inset: Theme.u(16)
        wide: true
        thumb: modelData.thumb || ""
        title: modelData.title || ""
        subtitle: pending ? qsTr("Saving, %1%").arg(Math.round(modelData.fraction * 100))
                          : Fmt.join([modelData.channelName, Fmt.bytes(modelData.size)])
        badge: Fmt.duration(modelData.duration)
        onClicked: if (!pending) page.app.watchVideo(modelData, [])
        IconButton {
            name: pending ? "close" : "trash"
            iconSize: 20
            label: pending ? qsTr("Stop") : qsTr("Delete")
            onClicked: {
                if (dl.pending) Downloads.cancel(dl.modelData.id)
                else { confirm.target = dl.modelData; confirm.open = true }
            }
        }
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.model.length === 0
        icon: "download"
        title: qsTr("No downloads")
        body: qsTr("Tap Download under a video to keep it for when you are offline.")
    }

    overlay: ConfirmSheet {
        id: confirm
        property var target: null
        title: qsTr("Delete this video?")
        body: confirm.target ? qsTr("%1 is removed from Videos.").arg(confirm.target.title) : ""
        confirmText: qsTr("Delete")
        onConfirmed: { confirm.open = false; page.app.deleteDownload(confirm.target.id) }
        onCancelled: confirm.open = false
    }
}
