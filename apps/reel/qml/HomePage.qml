import QtQuick
import Wild.Ui
import WildReel
import "MediaIcons.js" as MI

// Three tabs, as in Photos: Subscriptions (the feed), Search and Library.
Item {
    id: home
    property var app
    property Item pageStack
    property string tab: app.subscriptions.length > 0 ? "feed" : "search"

    function search(text) {
        if (searchView.fieldRef) searchView.fieldRef.text = text
        searchView.run(text)
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bottomBar.top

        FeedView {
            anchors.fill: parent
            app: home.app
            active: home.tab === "feed"
            opacity: active ? 1 : 0
            visible: opacity > 0
            onFindChannels: home.tab = "search"
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
        SearchView {
            id: searchView
            anchors.fill: parent
            app: home.app
            active: home.tab === "search"
            opacity: active ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
        LibraryView {
            anchors.fill: parent
            app: home.app
            opacity: home.tab === "library" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        }
    }

    Rectangle {
        id: bottomBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(58) + 1 + Theme.u(Theme.bottomInset > 0 ? 17 : 4)
        color: Theme.bgApp
        Rectangle { width: parent.width; height: 1; color: Theme.surface2 }
        Row {
            id: tabs
            x: Theme.u(20)
            y: 1
            width: parent.width - 2 * x
            Repeater {
                model: [
                    { key: "feed", text: qsTr("Subscriptions"), path: MI.feed },
                    { key: "search", text: qsTr("Search"), path: Icons.search },
                    { key: "library", text: qsTr("Library"), path: MI.library }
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
    }
}
