import QtQuick
import Wild.Ui
import WildFiles.Backend

// One folder, pushed from Home or from the folder above it: back, the
// folder's name, the sort order and New folder, then what is inside.
// Back ends a selection before it leaves the folder.
Item {
    id: page
    property var app
    property Item pageStack
    property string path

    function back() {
        if (picks.selecting) picks.end()
        else pageStack.pop()
    }

    Selection { id: picks }

    // WILD_APP_STATE: select the first item, then rename or move it.
    property bool startDone: false
    Connections {
        target: list.files
        function onEntriesChanged() {
            const state = Platform.startState
            if (page.startDone || list.count === 0 || ["select", "rename", "move"].indexOf(state) < 0) return
            page.startDone = true
            picks.start(list.paths[0])
            if (state === "rename") page.app.askRename(list.paths[0], picks)
            if (state === "move") page.app.pickFolder("move", picks.selectedPaths, page.path, picks)
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        y: Theme.topInset
        width: parent.width
        height: Theme.u(14 + 44 + 8)

        RoundButton {
            id: backButton
            x: Theme.u(Theme.pageMargin - 10)
            y: Theme.u(14)
            onClicked: page.back()
        }
        Label {
            anchors.left: backButton.right
            anchors.leftMargin: Theme.u(2)
            anchors.right: tools.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: backButton.verticalCenter
            text: Files.displayName(page.path)
            size: Theme.typePageTitle
            weight: 600
            tracking: -0.01
            elide: Text.ElideMiddle
            Accessible.role: Accessible.Heading
        }
        Row {
            id: tools
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(Theme.pageMargin)
            anchors.verticalCenter: backButton.verticalCenter
            spacing: Theme.u(8)
            Pill {
                visible: !picks.selecting
                text: Files.sort === "date" ? qsTr("Date") : Files.sort === "size" ? qsTr("Size") : qsTr("Name")
                onClicked: page.app.askSort()
            }
            RoundButton {
                visible: !picks.selecting && list.files.readable
                icon: "plus"
                size: 40
                Accessible.name: qsTr("New folder")
                onClicked: page.app.askNewFolder(page.path)
            }
            Pill {
                visible: picks.selecting
                text: qsTr("Cancel")
                onClicked: picks.end()
            }
        }
    }

    FileListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(8)
        anchors.bottom: bottomBar.visible ? bottomBar.top : parent.bottom
        app: page.app
        selection: picks
        path: page.path
        sort: Files.sort
        onOpened: (p, folder) => page.app.openItem(p, folder)
    }

    // An empty folder, or one the phone will not let Files read.
    Column {
        visible: list.count === 0 && !list.files.loading
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(120)
        spacing: Theme.u(8)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            path: Icons.folder
            size: 40
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(8) }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: list.files.readable ? qsTr("Nothing here yet") : qsTr("Files cannot open this folder")
            size: 20
            weight: 600
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - Theme.u(80)
            horizontalAlignment: Text.AlignHCenter
            text: list.files.readable ? qsTr("Files you save or move here show up in this list.")
                                      : qsTr("It belongs to the system or it is no longer there.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }

    SelectionBar {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: picks.selecting
        app: page.app
        selection: picks
        paths: list.paths
        folder: page.path
    }
}
