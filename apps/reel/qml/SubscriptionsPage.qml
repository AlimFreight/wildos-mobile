import QtQuick
import Wild.Ui
import WildReel

// The channels you follow. Kept on the phone; export and import as a plain
// list of channel ids would go here once Files can hand a file to an app.
PlainPage {
    id: page
    property var app
    title: qsTr("Subscriptions")
    bottomReserve: app.playerReserve
    model: app.subscriptions

    header: Column {
        width: page.list.width
        Label {
            x: Theme.u(22)
            text: page.title
            size: 22
            weight: 600
        }
        Item { width: 1; height: Theme.u(12) }
    }

    delegate: MediaRow {
        required property var modelData
        width: page.list.width
        inset: Theme.u(16)
        round: true
        coverSize: 48
        thumb: modelData.thumb || ""
        title: modelData.title
        onClicked: page.app.openChannel(modelData.id, modelData.title)
        Button {
            size: "small"
            style: "secondary"
            text: qsTr("Unsubscribe")
            onClicked: page.app.toggleSubscription(modelData)
        }
    }

    StateView {
        anchors.centerIn: parent
        width: parent.width - Theme.u(64)
        visible: page.app.subscriptions.length === 0
        icon: "person"
        title: qsTr("No subscriptions")
        body: qsTr("Open a channel and tap Subscribe.")
    }
}
