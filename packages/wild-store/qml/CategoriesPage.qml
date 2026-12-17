import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// The Categories tab (Store board): a tile for each category the catalogue
// gives, two across (56 high, 14 corners, #1a1d23), and the apps of the one
// tapped. A catalogue without categories shows every app instead, so the
// tab never stands empty or makes categories up.
Page {
    id: page
    title: qsTr("Categories")
    headerStyle: "large"
    background: Theme.bgApp

    readonly property var apps: { Store.catalogRevision; return Store.browse() }
    readonly property var categories: {
        Store.catalogRevision
        const seen = {}
        const out = []
        for (const id of apps) {
            for (const c of (Store.app(id).categories || [])) {
                if (!seen[c]) {
                    seen[c] = true
                    out.push(c)
                }
            }
        }
        return out.sort()
    }
    property string chosen: ""
    readonly property var shown: chosen === "" ? apps
        : apps.filter(id => (Store.app(id).categories || []).indexOf(chosen) >= 0)

    function openApp(id) { Window.window.push(Qt.resolvedUrl("AppPage.qml"), { appId: id }) }

    Item { width: 1; height: Theme.u(8) }

    Grid {
        x: Theme.u(16)
        width: parent.width - 2 * x
        visible: page.categories.length > 0
        columns: 2
        spacing: Theme.u(8)
        Repeater {
            model: page.categories
            delegate: Rectangle {
                required property string modelData
                width: (parent.width - Theme.u(8)) / 2
                height: Theme.u(56)
                radius: Theme.u(14)
                color: page.chosen === modelData ? Qt.tint("#1a1d23", Qt.rgba(1, 1, 1, 0.08)) : "#1a1d23"
                Label {
                    x: Theme.u(14)
                    width: parent.width - 2 * x
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData
                    size: 15
                    weight: 500
                    elide: Text.ElideRight
                }
                Pressable {
                    anchors.fill: parent
                    radius: parent.radius
                    onClicked: page.chosen = page.chosen === modelData ? "" : modelData
                }
            }
        }
    }

    Label {
        x: Theme.u(22)
        topPadding: Theme.u(page.categories.length > 0 ? 26 : 4)
        bottomPadding: Theme.u(12)
        text: page.chosen !== "" ? page.chosen : qsTr("All apps")
        size: 20
        weight: 600
        Accessible.role: Accessible.Heading
    }

    Repeater {
        model: page.shown
        delegate: AppRow {
            required property string modelData
            x: Theme.u(18)
            width: page.width - 2 * x
            height: implicitHeight
            appId: modelData
            onOpenPage: (id) => page.openApp(id)
        }
    }
}
