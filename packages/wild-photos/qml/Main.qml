import QtQuick
import Wild.Ui
import WildPhotos.Backend

// Photos: Library, Albums and Search tabs, the photo viewer, and the share
// sheet over everything.
AppWindow {
    id: win
    title: qsTr("Photos")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    initialPage: Component { HomePage { app: win } }

    // What the share sheet is sharing, and the selection it came from.
    property var sharePaths: []
    property bool sharing: false
    property var deletePaths: []

    signal photosDeleted()

    function openViewer(photos, index, originRect) {
        viewer.show(photos, index, originRect)
    }

    function share(paths) {
        if (paths.length === 0) return
        sharePaths = paths
        Sharer.refresh()
        sharing = true
    }

    function askDelete(paths) {
        if (paths.length === 0) return
        deletePaths = paths
        confirm.open = true
    }

    function thumb(path) {
        return path ? "image://thumb/" + encodeURIComponent(path) : ""
    }

    function showToast(text) {
        toast.show(text)
    }

    Connections {
        target: Launcher
        function onOpenRequested(path) {
            win.raise()
            win.requestActivate()
            if (path.length > 0) viewer.showPath(path)
        }
    }

    PhotoGrid {
        id: allPhotos
        library: Library
        onPhotosChanged: {
            if (Platform.startState.length === 0 || photos.length === 0 || startDone) return
            startDone = true
            if (Platform.startState === "viewer" || Platform.startState === "share") {
                viewer.show(photos, 0, Qt.rect(win.width / 2, win.height / 2, 0, 0))
            }
            if (Platform.startState === "share") share([photos[0]])
        }
        property bool startDone: false
    }

    Viewer {
        id: viewer
        anchors.fill: parent
        app: win
        Component.onCompleted: if (Launcher.initialPath.length > 0) showPath(Launcher.initialPath)
    }

    ShareSheet {
        id: shareSheet
        anchors.fill: parent
        open: win.sharing
        title: win.sharePaths.length === 1 ? qsTr("Share 1 photo") : qsTr("Share %1 photos").arg(win.sharePaths.length)
        subtitle: win.sharePaths.length > 0 ? Library.takenText(win.sharePaths[0]) : ""
        thumbnail: win.thumb(win.sharePaths.length > 0 ? win.sharePaths[0] : "")
        people: Sharer.people
        apps: Sharer.apps.map(a => ({ name: a.name, icon: a.icon ? a.icon : "qrc:/qt/qml/WildPhotos/assets/share-" + a.key + ".svg" }))
        stripMetadata: Sharer.stripMetadata
        onClosed: win.sharing = false
        onStripToggled: (on) => { Sharer.stripMetadata = on }
        onPersonPicked: (i) => Sharer.sendTo(Sharer.people[i].number, win.sharePaths)
        onAppPicked: (i) => Sharer.openIn(Sharer.apps[i].id, win.sharePaths)
        onCopyPicked: Sharer.copy(win.sharePaths)
        onSaveToFilesPicked: Sharer.saveToFiles(win.sharePaths)
        onPrintPicked: Sharer.print(win.sharePaths)
    }

    Connections {
        target: Sharer
        function onFinished(message, ok) {
            if (ok) win.sharing = false
            if (message.length > 0) toast.show(message)
        }
    }

    Sheet {
        id: confirm
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(232) + Theme.bottomInset
        open: false
        spacing: 12
        onClosed: open = false

        Label {
            width: parent.width
            text: win.deletePaths.length === 1 ? qsTr("Delete this photo?") : qsTr("Delete %1 photos?").arg(win.deletePaths.length)
            size: 20
            weight: 600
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
                    const n = Library.trash(win.deletePaths)
                    confirm.open = false
                    viewer.removed(win.deletePaths)
                    win.photosDeleted()
                    if (n < win.deletePaths.length) toast.show(qsTr("Some photos could not be deleted"))
                }
            }
        }
    }

    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(96) + Theme.bottomInset
    }
}
