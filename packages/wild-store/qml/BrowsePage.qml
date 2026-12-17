import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// "See all": every app the Store lists, the ones Wild OS picked first.
// A ScrollList (stretch overscroll), as the list can grow long.
Item {
    id: root
    readonly property var apps: { Store.catalogRevision; return Store.browse() }

    function openApp(id) { Window.window.push(Qt.resolvedUrl("AppPage.qml"), { appId: id }) }
    function back() { Window.window.pop() }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    ScrollList {
        id: list
        anchors.fill: parent
        model: root.apps
        cacheBuffer: Theme.u(600)
        reuseItems: true
        header: Item {
            width: list.width
            height: Theme.topInset + heading.height + Theme.u(12)
            PageHeader {
                id: heading
                y: Theme.topInset
                width: parent.width
                title: qsTr("Apps for phones")
                onBack: root.back()
            }
        }
        delegate: Item {
            required property string modelData
            width: list.width
            height: row.implicitHeight
            AppRow {
                id: row
                x: Theme.u(18)
                width: parent.width - 2 * x
                height: implicitHeight
                appId: modelData
                onOpenPage: (id) => root.openApp(id)
            }
        }
        footer: Item { width: 1; height: Theme.u(24) + Theme.bottomInset }
    }
}
