import QtQuick
import Wild.Ui
import WildFiles.Backend

// Home: the title, search, the places with how much is in each, how full
// the phone is, and the files changed in the last 30 days. Typing in the
// search swaps Recent for what matches anywhere on the phone.
Item {
    id: home
    property var app
    property Item pageStack

    readonly property bool searching: field.text.trim().length > 0
    readonly property var shown: searching ? results : recent

    Selection { id: picks }

    // On Home, Back ends a selection, then clears the search, before it
    // closes the app.
    readonly property bool takesBack: (picks.selecting || searching) && !!pageStack && pageStack.currentItem === home
    onTakesBackChanged: takesBack ? BackHandlers.add(home, () => {
        if (picks.selecting) picks.end()
        else field.text = ""
    }) : BackHandlers.remove(home)
    Component.onDestruction: BackHandlers.remove(home)
    onSearchingChanged: picks.end()
    Component.onCompleted: if (Platform.startState === "search") field.text = "re"

    function openPlace(path) {
        picks.end()
        field.input.focus = false
        app.openFolder(path)
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    LargeHeader {
        id: header
        width: parent.width
        title: qsTr("Files")
        actionText: picks.selecting ? qsTr("Cancel") : ""
        onActionClicked: picks.end()
    }

    SearchField {
        id: field
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(4)
        placeholder: qsTr("Search files")
    }

    FileListView {
        id: recent
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(10)
        anchors.bottom: bottomBar.visible ? bottomBar.top : parent.bottom
        visible: !home.searching
        app: home.app
        selection: picks
        mode: "recent"
        onOpened: (p, folder) => home.app.openItem(p, folder)

        header: Column {
            width: recent.width
            spacing: 0

            Item { width: 1; height: Theme.u(6) }

            Repeater {
                model: Files.places
                delegate: FileRow {
                    required property var modelData
                    required property int index
                    width: recent.width
                    inset: Theme.u(16)
                    app: home.app
                    name: modelData.title
                    kind: "folder"
                    iconKey: modelData.key
                    value: modelData.count === 0 ? qsTr("Empty")
                        : modelData.count === 1 ? qsTr("1 item") : qsTr("%1 items").arg(modelData.count)
                    first: index === 0
                    last: index === Files.places.length - 1
                    onClicked: home.openPlace(modelData.path)
                }
            }

            Item { width: 1; height: Theme.u(16) }

            StorageCard {
                x: Theme.u(16)
                width: recent.width - 2 * x
                total: Files.storageTotal
                free: Files.storageFree
            }

            Item {
                width: recent.width
                height: Theme.u(20) + recentHeading.height + Theme.u(8)
                SectionHeader {
                    id: recentHeading
                    x: Theme.u(22)
                    y: Theme.u(20)
                    text: qsTr("Recent")
                }
            }
        }

        footer: Label {
            x: Theme.u(22)
            width: recent.width - 2 * x
            visible: recent.count === 0 && !recent.files.loading
            height: visible ? implicitHeight + Theme.u(8) : 0
            text: qsTr("Nothing has changed in the last 30 days.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }

    FileListView {
        id: results
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(10)
        anchors.bottom: bottomBar.visible ? bottomBar.top : parent.bottom
        visible: home.searching
        app: home.app
        selection: picks
        mode: "search"
        path: Files.home
        query: field.text
        onOpened: (p, folder) => folder ? home.openPlace(p) : Files.open(p)
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(48)
        width: parent.width - Theme.u(80)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        visible: home.searching && results.count === 0 && !results.files.loading
        text: qsTr("Nothing matches %1.").arg(field.text.trim())
        size: 15
        color: Theme.textSecondary
    }

    SelectionBar {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: picks.selecting
        app: home.app
        selection: picks
        paths: home.shown.paths
        folder: Files.home
    }
}
