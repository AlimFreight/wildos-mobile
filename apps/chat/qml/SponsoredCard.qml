import QtQuick
import Wild.Ui

// Telegram's sponsored message in a channel. Telegram's API terms (3.3)
// require every client that shows channels to show these; it is labelled
// as what it is, and the app adds no advertising of its own.
Rectangle {
    id: card
    property var info: ({})
    signal opened(string url)
    height: column.height + Theme.u(24)
    radius: Theme.u(22)
    color: Theme.surface1
    border.color: Theme.border
    border.width: 1
    Column {
        id: column
        x: Theme.u(16)
        y: Theme.u(12)
        width: parent.width - 2 * x
        spacing: Theme.u(4)
        Label {
            text: card.info.recommended ? qsTr("Recommended") : qsTr("Sponsored")
            size: 12
            weight: 600
            color: Theme.textSecondary
        }
        Label {
            width: parent.width
            text: card.info.title || ""
            size: 15
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            text: card.info.text || ""
            size: 15
            wrapMode: Text.WordWrap
            color: Theme.textBody
        }
        Label {
            visible: (card.info.info || "").length > 0
            width: parent.width
            text: card.info.info || ""
            size: 12
            wrapMode: Text.WordWrap
            color: Theme.textSecondary
        }
        Button {
            visible: (card.info.button || "").length > 0
            width: parent.width
            text: card.info.button || ""
            style: "secondary"
            size: "small"
            onClicked: card.opened(card.info.url || "")
        }
    }
}
