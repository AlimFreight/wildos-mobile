import QtQuick
import Wild.Ui
import WildFiles.Backend

// The bottom bar while selecting, in the style of Photos' SelectionBar:
// Move and Copy, the count with Select all under it, then Rename (one item)
// and Delete. border-top #1d1f21, 58 high.
Rectangle {
    id: bar
    property var app
    property var selection
    // Every row on screen, in order, for Select all.
    property var paths: []
    // Where the picker starts for Move and Copy.
    property string folder

    readonly property int count: selection ? selection.selectedCount : 0
    readonly property bool allSelected: paths.length > 0 && count >= paths.length
        && paths.every(p => bar.selection.selected[p] === true)

    height: Theme.u(58) + 1 + Theme.u(Theme.bottomInset > 0 ? 17 : 4)
    color: Theme.bgApp

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.surface2
    }

    Row {
        id: actions
        x: Theme.u(12)
        y: 1
        width: parent.width - 2 * x

        TabButton {
            width: actions.width / 5
            text: qsTr("Move")
            path: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2zM9 13h6M13 10.5l2.5 2.5-2.5 2.5"
            current: bar.count > 0
            enabled: bar.count > 0
            onClicked: bar.app.pickFolder("move", bar.selection.selectedPaths, bar.folder, bar.selection)
        }
        TabButton {
            width: actions.width / 5
            text: qsTr("Copy")
            path: "M11 9h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-8a2 2 0 0 1-2-2v-8a2 2 0 0 1 2-2zM5 15V5a2 2 0 0 1 2-2h10"
            current: bar.count > 0
            enabled: bar.count > 0
            onClicked: bar.app.pickFolder("copy", bar.selection.selectedPaths, bar.folder, bar.selection)
        }
        Item {
            width: actions.width / 5
            height: Theme.u(58)
            Column {
                anchors.centerIn: parent
                spacing: Theme.u(4)
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: bar.count === 0 ? qsTr("Select")
                        : bar.count === 1 ? qsTr("1 selected") : qsTr("%1 selected").arg(bar.count)
                    size: 13
                    weight: 600
                    color: Theme.textSecondary
                }
                Label {
                    id: all
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: bar.paths.length > 0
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
                onClicked: bar.allSelected ? bar.selection.selectNone(bar.paths) : bar.selection.selectAll(bar.paths)
            }
        }
        TabButton {
            width: actions.width / 5
            text: qsTr("Rename")
            path: "M4 20h4L18.5 9.5a2.1 2.1 0 0 0-4-4L4 16zM13.5 6.5l4 4"
            current: bar.count === 1
            enabled: bar.count === 1
            onClicked: bar.app.askRename(bar.selection.selectedPaths[0], bar.selection)
        }
        TabButton {
            width: actions.width / 5
            text: qsTr("Delete")
            path: Icons.trash
            current: bar.count > 0
            enabled: bar.count > 0
            onClicked: bar.app.askDelete(bar.selection.selectedPaths, bar.selection)
        }
    }
}
