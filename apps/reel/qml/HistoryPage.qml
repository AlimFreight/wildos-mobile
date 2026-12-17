import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// What you watched, newest first, on this phone only.
PlainPage {
    id: page
    property var app
    title: qsTr("History")
    bottomReserve: app.playerReserve
    model: app.history

    trailing: Label {
        text: qsTr("Clear")
        size: 15
        weight: 600
        color: Theme.accent
        visible: page.app.history.length > 0
        height: Theme.u(44)
        verticalAlignment: Text.AlignVCenter
        rightPadding: Theme.u(8)
        Pressable { anchors.fill: parent; onClicked: confirm.open = true }
    }

    header: Column {
        width: page.list.width
        Label { x: Theme.u(22); text: page.title; size: 22; weight: 600 }
        Item { width: 1; height: Theme.u(12) }
    }

    delegate: MediaRow {
        required property var modelData
        width: page.list.width
        inset: Theme.u(16)
        wide: true
        thumb: modelData.thumb || ""
        title: modelData.title
        subtitle: modelData.channelName || ""
        detail: Fmt.ago(modelData.watched)
        badge: Fmt.duration(modelData.duration)
        onClicked: page.app.watchVideo(modelData, [])
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.app.history.length === 0
        icon: "timer"
        title: qsTr("Nothing watched yet")
        body: page.app.settings.keepHistory ? qsTr("Videos you watch are listed here, on this phone only.")
                                            : qsTr("History is off in Settings.")
    }

    overlay: ConfirmSheet {
        id: confirm
        title: qsTr("Clear history?")
        body: qsTr("This removes the list of videos you watched from this phone.")
        confirmText: qsTr("Clear history")
        onConfirmed: { confirm.open = false; page.app.clearHistory() }
        onCancelled: confirm.open = false
    }
}
