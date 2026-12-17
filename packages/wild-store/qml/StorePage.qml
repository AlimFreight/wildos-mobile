import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// The Discover tab ("Store" board): the title, the search field and every
// app, A to Z. Typing replaces the list with results. Without a catalogue
// it shows the offline, loading or error state in the same place. Updates
// has its own tab (StoreHome).
Page {
    id: page
    headerStyle: "none"
    background: Theme.bgApp
    bottomPadding: 16

    readonly property string query: search.text.trim()
    readonly property bool searching: query.length > 0
    readonly property var results: {
        Store.catalogRevision
        return searching ? Store.search(query) : []
    }
    readonly property var apps: {
        Store.catalogRevision
        return Store.browse().slice().sort((a, b) => Store.app(a).name.localeCompare(Store.app(b).name))
    }

    function openPage(file) { Window.window.push(Qt.resolvedUrl(file)) }
    function openApp(id) {
        if (id) Window.window.push(Qt.resolvedUrl("AppPage.qml"), { appId: id })
    }

    // Title row: 18 below the status row.
    Item {
        width: parent.width
        height: Theme.u(18 + 40)

        Label {
            x: Theme.u(22)
            y: Theme.u(18)
            text: qsTr("Store")
            size: 34
            weight: 600
            tracking: -0.015
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(40)
            Accessible.role: Accessible.Heading
        }
    }

    Item { width: 1; height: Theme.u(14) }

    SearchField {
        id: search
        x: Theme.u(16)
        width: parent.width - 2 * x
        placeholder: qsTr("Search apps")
        enabled: Store.status === "ready"
    }

    // A catalogue from before, while there is no connection now.
    Item {
        width: parent.width
        height: visible ? Theme.u(36) : 0
        visible: Store.status === "ready" && !Store.online
        Row {
            x: Theme.u(22)
            anchors.bottom: parent.bottom
            spacing: Theme.u(8)
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "wifiOff"
                size: 16
                color: Theme.textSecondary
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("You’re offline. Connect to get or update apps.")
                size: 14
                color: Theme.textSecondary
            }
        }
    }

    // Front: every app, A to Z. The featured card and "Works great on Wild
    // OS" only ever showed Wild OS's own apps again (2026-11-28).
    Column {
        width: parent.width
        visible: Store.status === "ready" && !page.searching

        Item { width: 1; height: Theme.u(12) }
        Repeater {
            model: page.apps
            delegate: AppRow {
                required property string modelData
                x: Theme.u(18)
                width: page.width - 2 * x
                height: implicitHeight
                appId: modelData
                onOpenPage: (id) => page.openApp(id)
            }
        }
        AndroidSection {
            width: parent.width
        }
        Item { width: 1; height: Theme.u(24) }
    }

    // Search results.
    Column {
        width: parent.width
        visible: Store.status === "ready" && page.searching
        Item { width: 1; height: Theme.u(12) }
        Repeater {
            model: page.results
            delegate: AppRow {
                required property string modelData
                x: Theme.u(18)
                width: page.width - 2 * x
                height: implicitHeight
                appId: modelData
                onOpenPage: (id) => page.openApp(id)
            }
        }
        StatePanel {
            x: Theme.u(16)
            width: page.width - 2 * x
            height: implicitHeight
            visible: page.results.length === 0
            icon: "search"
            iconColor: Theme.textSecondary
            title: qsTr("Nothing found for “%1”").arg(page.query)
            body: qsTr("Try another word, or check the spelling.")
        }
    }

    // No catalogue yet: loading, offline or an error.
    Column {
        width: parent.width
        visible: Store.status !== "ready"
        spacing: Theme.u(12)
        Item { width: 1; height: Theme.u(4) }

        StatePanel {
            x: Theme.u(16)
            width: page.width - 2 * x
            height: implicitHeight
            visible: Store.status === "offline"
            icon: "wifiOff"
            title: qsTr("You’re offline")
            body: qsTr("Connect to Wi-Fi or mobile data to see apps. The apps you have keep working.")
            action: qsTr("Try again")
            busy: Store.refreshing
            onTriggered: Store.refresh()
        }
        StatePanel {
            x: Theme.u(16)
            width: page.width - 2 * x
            height: implicitHeight
            visible: Store.status === "error"
            icon: "warning"
            iconColor: Theme.privacyOn
            title: qsTr("The Store could not load apps")
            body: Store.message
            action: qsTr("Try again")
            busy: Store.refreshing
            onTriggered: Store.refresh()
        }

        // Loading: the front's shapes, without content.
        Column {
            width: parent.width
            visible: Store.status === "loading"
            spacing: Theme.u(16)
            Rectangle {
                x: Theme.u(16)
                width: page.width - 2 * x
                height: Theme.u(196)
                radius: Theme.u(22)
                color: Theme.surface1
            }
            Repeater {
                model: 4
                delegate: Item {
                    x: Theme.u(18)
                    width: page.width - 2 * x
                    height: Theme.u(60)
                    Rectangle { width: Theme.u(54); height: width; radius: width * 15 / 64; color: Theme.surface1 }
                    Rectangle { x: Theme.u(68); y: Theme.u(8); width: Theme.u(120); height: Theme.u(14); radius: height / 2; color: Theme.surface1 }
                    Rectangle { x: Theme.u(68); y: Theme.u(32); width: Theme.u(180); height: Theme.u(12); radius: height / 2; color: Theme.surface1 }
                }
            }
            Label {
                x: Theme.u(22)
                text: qsTr("Getting the app list")
                size: 14
                color: Theme.textSecondary
            }
        }
    }
}
