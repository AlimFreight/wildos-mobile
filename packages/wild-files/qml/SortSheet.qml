import QtQuick
import Wild.Ui
import WildFiles.Backend

// Sort by name, date or size. Every folder uses the order picked here, and
// it stays picked the next time Files opens.
Item {
    id: sheet
    property bool open: false

    visible: open || scrim.opacity > 0

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#000000"
        opacity: sheet.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea {
            anchors.fill: parent
            enabled: sheet.open
            onClicked: sheet.open = false
        }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(10 + 5 + 16) + column.height + Theme.u(24) + Theme.bottomInset
        open: sheet.open
        onClosed: sheet.open = false

        Column {
            id: column
            width: parent.width
            spacing: Theme.u(12)
            Label {
                width: parent.width
                text: qsTr("Sort by")
                size: 20
                weight: 600
            }
            ListGroup {
                width: parent.width
                Repeater {
                    model: [
                        { key: "name", title: qsTr("Name"), subtitle: qsTr("A to Z, folders first") },
                        { key: "date", title: qsTr("Date"), subtitle: qsTr("Newest first") },
                        { key: "size", title: qsTr("Size"), subtitle: qsTr("Largest first") }
                    ]
                    delegate: ListRow {
                        required property var modelData
                        title: modelData.title
                        subtitle: modelData.subtitle
                        iconStyle: "none"
                        chevron: false
                        Accessible.selected: Files.sort === modelData.key
                        onClicked: {
                            Files.sort = modelData.key
                            sheet.open = false
                        }
                        Icon {
                            visible: Files.sort === modelData.key
                            name: "check"
                            size: 22
                            color: Theme.accentText
                        }
                    }
                }
            }
        }
    }
}
