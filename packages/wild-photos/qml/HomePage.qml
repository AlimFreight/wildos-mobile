import QtQuick
import Wild.Ui
import WildPhotos.Backend

// The three tabs from the Photos board (Library, Albums, Search) and the
// selection bar that replaces the tabs while photos are being selected.
Item {
    id: home
    property var app
    property Item pageStack
    property string tab: "library"

    // Selection, shared by every grid on this page.
    property bool selecting: false
    property var selected: ({})
    readonly property var selectedPaths: Object.keys(selected)
    readonly property int selectedCount: selectedPaths.length
    // An album pushed over this page, while it is open.
    property Item albumGrid: null
    // What Select all takes: the grid on screen.
    readonly property var shownPhotos: albumGrid ? albumGrid.photos
        : tab === "library" ? libraryView.photos
        : tab === "search" ? searchView.photos : []

    function toggleSelected(path) {
        const s = Object.assign({}, selected)
        if (s[path]) delete s[path]
        else s[path] = true
        selected = s
    }
    function selectAll(paths) {
        const s = Object.assign({}, selected)
        for (const p of paths) s[p] = true
        selected = s
    }
    function selectNone(paths) {
        const s = Object.assign({}, selected)
        for (const p of paths) delete s[p]
        selected = s
    }
    function endSelection() {
        selecting = false
        selected = ({})
    }

    Connections {
        target: home.app
        function onPhotosDeleted() { home.endSelection() }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: pages
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bottomBar.top

        LibraryView {
            id: libraryView
            anchors.fill: parent
            home: home
            opacity: home.tab === "library" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
        AlbumsView {
            anchors.fill: parent
            home: home
            opacity: home.tab === "albums" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
        SearchView {
            id: searchView
            anchors.fill: parent
            home: home
            active: home.tab === "search"
            opacity: home.tab === "search" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
    }

    // Tabs, or Share and Delete while selecting. border-top #1d1f21, 58 high.
    Rectangle {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(58) + 1 + Theme.u(Theme.bottomInset > 0 ? 17 : 4)
        color: Theme.bgApp

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.surface2
        }

        Row {
            id: tabs
            x: Theme.u(20)
            y: 1
            width: parent.width - 2 * x
            visible: !home.selecting
            Repeater {
                model: [
                    { key: "library", text: qsTr("Library"), path: Icons.apps },
                    { key: "albums", text: qsTr("Albums"), path: "M5 6h14a2 2 0 0 1 2 2v11a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-11a2 2 0 0 1 2 -2zM6 3h12" },
                    { key: "search", text: qsTr("Search"), path: Icons.search }
                ]
                delegate: TabButton {
                    required property var modelData
                    width: tabs.width / 3
                    text: modelData.text
                    path: modelData.path
                    current: home.tab === modelData.key
                    onClicked: home.tab = modelData.key
                }
            }
        }

        SelectionBar {
            x: Theme.u(20)
            y: 1
            width: parent.width - 2 * x
            visible: home.selecting
            home: home
            photos: home.shownPhotos
        }
    }
}
