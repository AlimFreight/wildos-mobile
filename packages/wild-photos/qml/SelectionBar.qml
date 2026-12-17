import QtQuick
import Wild.Ui

// Share and Delete either side of the count while selecting, with Select
// all under the count for the grid on screen. Home's bottom bar and an
// album's both use it.
Row {
    id: bar
    property var home
    // Every photo in the grid on screen, in order.
    property var photos: []

    readonly property bool allSelected: photos.length > 0 && home.selectedCount >= photos.length
        && photos.every(p => home.selected[p] === true)

    TabButton {
        width: bar.width / 3
        text: qsTr("Share")
        path: "M12 15V3M7 8l5-5 5 5M5 12v7a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-7"
        current: bar.home.selectedCount > 0
        enabled: bar.home.selectedCount > 0
        onClicked: bar.home.app.share(bar.home.selectedPaths)
    }
    Item {
        width: bar.width / 3
        height: Theme.u(58)
        Column {
            anchors.centerIn: parent
            spacing: Theme.u(4)
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: bar.home.selectedCount === 0 ? qsTr("Select photos")
                    : bar.home.selectedCount === 1 ? qsTr("1 selected") : qsTr("%1 selected").arg(bar.home.selectedCount)
                size: 13
                weight: 600
                color: Theme.textSecondary
            }
            Label {
                id: all
                anchors.horizontalCenter: parent.horizontalCenter
                visible: bar.photos.length > 0
                text: bar.allSelected ? qsTr("Select none") : qsTr("Select all")
                size: 13
                weight: 600
                Accessible.role: Accessible.Button
                Accessible.name: text
            }
        }
        Pressable {
            anchors.fill: parent
            visible: all.visible
            feedback: false
            onClicked: bar.allSelected ? bar.home.selectNone(bar.photos) : bar.home.selectAll(bar.photos)
        }
    }
    TabButton {
        width: bar.width / 3
        text: qsTr("Delete")
        path: Icons.trash
        current: bar.home.selectedCount > 0
        enabled: bar.home.selectedCount > 0
        onClicked: bar.home.app.askDelete(bar.home.selectedPaths)
    }
}
