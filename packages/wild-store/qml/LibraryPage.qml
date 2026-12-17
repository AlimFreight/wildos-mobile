import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// The Library tab (Store board): every app on this phone that came from the
// Store, each with Open, Update or its progress.
Page {
    id: page
    title: qsTr("Library")
    headerStyle: "large"
    background: Theme.bgApp

    function openApp(id) { Window.window.push(Qt.resolvedUrl("AppPage.qml"), { appId: id }) }

    // Store settings (its sources), beside the title.
    RoundButton {
        parent: page.header
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        y: Theme.u(page.header.topPadding) + (Theme.fs(42) - height) / 2
        icon: "settings"
        Accessible.name: qsTr("Store settings")
        onClicked: Window.window.push(Qt.resolvedUrl("StoreSettingsPage.qml"))
    }

    Item { width: 1; height: Theme.u(8) }

    Repeater {
        model: Store.installed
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
        visible: Store.installed.length === 0
        icon: "apps"
        iconColor: Theme.textSecondary
        title: qsTr("No apps from the Store yet")
        body: qsTr("Apps you get from the Store show up here.")
    }
}
