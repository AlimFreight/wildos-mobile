import QtQuick
import Wild.Ui
import WildFiles.Backend

// Where a move or copy goes: folders only, starting where the files are.
// Tap a folder to go into it; Back goes up one, and leaves from the top.
Item {
    id: page
    property var app
    property Item pageStack
    property string mode: "move"
    property var paths: []
    property string path
    // The selection the files came from, ended once they go.
    property var selection: null

    readonly property bool moving: mode === "move"
    // Not into a folder that is being moved or copied, and a move needs
    // somewhere other than where the files already are.
    readonly property bool canDrop: !paths.some(p => page.path === p || page.path.startsWith(p + "/"))
        && !(moving && paths.every(p => Files.parentOf(p) === page.path))

    function back() {
        if (path !== Files.home && path !== "/") path = Files.parentOf(path)
        else pageStack.pop()
    }

    function drop() {
        if (moving) Files.move(paths, path)
        else Files.copy(paths, path)
        if (selection) selection.end()
        pageStack.pop()
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        y: Theme.topInset
        width: parent.width
        height: Theme.u(14 + 44)

        RoundButton {
            id: backButton
            x: Theme.u(Theme.pageMargin - 10)
            y: Theme.u(14)
            onClicked: page.back()
        }
        Label {
            anchors.left: backButton.right
            anchors.leftMargin: Theme.u(2)
            anchors.right: newFolder.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: backButton.verticalCenter
            text: Files.displayName(page.path)
            size: Theme.typePageTitle
            weight: 600
            tracking: -0.01
            elide: Text.ElideMiddle
            Accessible.role: Accessible.Heading
        }
        RoundButton {
            id: newFolder
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(Theme.pageMargin)
            anchors.verticalCenter: backButton.verticalCenter
            icon: "plus"
            size: 40
            Accessible.name: qsTr("New folder")
            onClicked: page.app.askNewFolder(page.path)
        }
    }

    Label {
        id: hint
        x: Theme.u(22)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(8)
        width: parent.width - 2 * x
        text: page.moving
            ? (page.paths.length === 1 ? qsTr("Move 1 item to a folder") : qsTr("Move %1 items to a folder").arg(page.paths.length))
            : (page.paths.length === 1 ? qsTr("Copy 1 item to a folder") : qsTr("Copy %1 items to a folder").arg(page.paths.length))
        size: 15
        color: Theme.textSecondary
        elide: Text.ElideRight
    }

    FileListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: hint.bottom
        anchors.topMargin: Theme.u(12)
        anchors.bottom: actions.top
        app: page.app
        selectable: false
        foldersOnly: true
        path: page.path
        sort: "name"
        onOpened: (p, folder) => page.path = p
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: hint.bottom
        anchors.topMargin: Theme.u(64)
        visible: list.count === 0 && !list.files.loading
        text: qsTr("No folders in here")
        size: 17
        color: Theme.textSecondary
    }

    Rectangle {
        id: actions
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: buttons.height + Theme.u(12 + 16) + Theme.bottomInset
        color: Theme.bgApp

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.surface2
        }

        Row {
            id: buttons
            x: Theme.u(16)
            y: Theme.u(12)
            width: parent.width - 2 * x
            spacing: Theme.u(10)
            Button {
                width: (parent.width - parent.spacing) / 2
                text: qsTr("Cancel")
                style: "secondary"
                size: "medium"
                onClicked: page.pageStack.pop()
            }
            Button {
                width: (parent.width - parent.spacing) / 2
                text: page.moving ? qsTr("Move here") : qsTr("Copy here")
                size: "medium"
                enabled: page.canDrop && list.files.readable
                onClicked: page.drop()
            }
        }
    }
}
