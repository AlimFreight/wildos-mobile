import QtQuick
import Wild.Ui
import WildFiles.Backend

// Files: Home with the places, Recent and search, a page per folder, and
// the sheets for delete, rename and new folder over everything.
AppWindow {
    id: win
    title: qsTr("Files")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    initialPage: Component { HomePage { app: win } }

    // Line icons for each kind of file, on the 24 unit grid.
    readonly property var kindIcons: ({
        folder: Icons.folder,
        image: "M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-12a2 2 0 0 1 2 -2zM3 16l5-5 4 4 3-3 6 6M15.5 7.5a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3z",
        video: "M4 6h11a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-11a2 2 0 0 1 -2 -2v-8a2 2 0 0 1 2 -2zM17 10l5-3v10l-5-3",
        audio: "M9 18V5l11-2v13M6 15a3 3 0 1 1 0 6a3 3 0 1 1 0 -6zM17 13a3 3 0 1 1 0 6a3 3 0 1 1 0 -6z",
        document: "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8zM14 3v5h5M9 13h6M9 17h6",
        archive: "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8zM14 3v5h5M11 5h2M11 9h2M11 13h2v3h-2z",
        file: "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8zM14 3v5h5",
        downloads: Icons.download,
        pictures: "M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-12a2 2 0 0 1 2 -2zM3 16l5-5 4 4 3-3 6 6M15.5 7.5a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3z",
        videos: "M4 6h11a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-11a2 2 0 0 1 -2 -2v-8a2 2 0 0 1 2 -2zM17 10l5-3v10l-5-3",
        documents: "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8zM14 3v5h5M9 13h6M9 17h6",
        music: "M9 18V5l11-2v13M6 15a3 3 0 1 1 0 6a3 3 0 1 1 0 -6zM17 13a3 3 0 1 1 0 6a3 3 0 1 1 0 -6z",
        phone: Icons.phone
    })

    function kindIcon(kind) {
        return kindIcons[kind] !== undefined ? kindIcons[kind] : kindIcons.file
    }

    function thumb(path) {
        return path ? "image://thumb/" + encodeURIComponent(path) : ""
    }

    function openFolder(path) {
        push(folderPage, { path: path })
    }

    function openItem(path, folder) {
        if (folder) openFolder(path)
        else Files.open(path)
    }

    // What the delete sheet is asking about, and the selection to end.
    property var deletePaths: []
    property var deleteSelection: null

    function askDelete(paths, selection) {
        if (paths.length === 0) return
        deletePaths = paths
        deleteSelection = selection
        confirm.open = true
    }

    function askRename(path, selection) {
        nameSheet.ask(qsTr("Rename"), path.substring(path.lastIndexOf("/") + 1), qsTr("Rename"),
                      Files.parentOf(path), path, name => {
            Files.rename(path, name)
            if (selection) selection.end()
        })
    }

    function askNewFolder(dir) {
        nameSheet.ask(qsTr("New folder"), "", qsTr("Make folder"), dir, "", name => Files.makeFolder(dir, name))
    }

    function askSort() {
        sortSheet.open = true
    }

    // Move or copy: pick the folder, starting where the files are.
    function pickFolder(mode, paths, from, selection) {
        if (paths.length === 0) return
        push(pickerPage, { mode: mode, paths: paths, path: from, selection: selection })
    }

    Connections {
        target: Launcher
        function onOpenRequested(path) {
            win.raise()
            win.requestActivate()
            if (path.length === 0) return
            win.stack.popTo(win.stack.pages[0])
            win.push(folderPage, { path: path }, true)
        }
    }

    Connections {
        target: Files
        function onFinished(message, ok) {
            if (message.length > 0) toast.show(message)
        }
    }

    // Later, so Home is the first page underneath whatever order the window
    // and its stack finish loading in.
    Component.onCompleted: {
        if (Launcher.initialPath.length > 0) Qt.callLater(() => push(folderPage, { path: Launcher.initialPath }, true))
        if (Platform.startState === "sort") Qt.callLater(askSort)
    }

    Component {
        id: folderPage
        FolderPage { app: win }
    }
    Component {
        id: pickerPage
        FolderPickerPage { app: win }
    }

    Item {
        id: confirm
        property bool open: false
        anchors.fill: parent
        visible: open || scrim.opacity > 0

        Rectangle {
            id: scrim
            anchors.fill: parent
            color: "#000000"
            opacity: confirm.open ? 0.5 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
            MouseArea {
                anchors.fill: parent
                enabled: confirm.open
                onClicked: confirm.open = false
            }
        }

        Sheet {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Theme.u(232) + Theme.bottomInset
            open: confirm.open
            spacing: 12
            onClosed: confirm.open = false

            Label {
                width: parent.width
                text: win.deletePaths.length === 1
                    ? qsTr("Delete %1?").arg(win.deletePaths[0].substring(win.deletePaths[0].lastIndexOf("/") + 1))
                    : qsTr("Delete %1 items?").arg(win.deletePaths.length)
                size: 20
                weight: 600
                elide: Text.ElideMiddle
            }
            Label {
                width: parent.width
                text: win.deletePaths.length === 1 ? qsTr("It moves to the trash on this phone.") : qsTr("They move to the trash on this phone.")
                size: 15
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Row {
                width: parent.width
                spacing: Theme.u(10)
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: qsTr("Cancel")
                    style: "secondary"
                    size: "medium"
                    onClicked: confirm.open = false
                }
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: qsTr("Delete")
                    style: "destructive"
                    size: "medium"
                    onClicked: {
                        Files.trash(win.deletePaths)
                        confirm.open = false
                        if (win.deleteSelection) win.deleteSelection.end()
                    }
                }
            }
        }
    }

    SortSheet {
        id: sortSheet
        anchors.fill: parent
    }

    NameSheet {
        id: nameSheet
        anchors.fill: parent
    }

    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(96) + Theme.bottomInset
    }
}
