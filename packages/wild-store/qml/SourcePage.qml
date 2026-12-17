import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// One source from Store settings: its address, the root key every
// catalogue from it must be signed under, and how many apps it lists. A
// source the person added can be removed here; the ones that come with the
// phone cannot.
Page {
    id: page
    property string name
    readonly property var source: { Sources.list; return Sources.source(name) }
    readonly property var installed: source.installed || []

    title: source.title || ""
    headerStyle: "nav"
    headerTopPadding: 54
    background: Theme.bgApp

    Component.onCompleted: Sources.clear()
    Connections {
        target: Sources
        function onStateChanged() { if (Sources.error.length > 0) confirm.open = false }
        function onRemoved(removedName) {
            if (removedName !== page.name) return
            confirm.open = false
            Store.refresh()
            Window.window.pop()
        }
    }

    Item { width: 1; height: Theme.u(10) }
    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
    Item { width: 1; height: Theme.u(18) }

    Rectangle {
        x: Theme.u(16)
        width: parent.width - 2 * x
        height: facts.height + 2 * Theme.u(6)
        radius: Theme.u(16)
        color: "#1a1d23"

        Column {
            id: facts
            x: Theme.u(14)
            y: Theme.u(6)
            width: parent.width - 2 * x
            Repeater {
                model: [
                    [qsTr("Address"), page.source.url || ""],
                    [qsTr("Channel"), page.source.channel || ""],
                    [qsTr("Apps"), page.source.appCount !== undefined ? String(page.source.appCount)
                                   : qsTr("Not fetched yet")],
                    [page.source.fingerprints && page.source.fingerprints.length > 1 ? qsTr("Root key fingerprints")
                                   : qsTr("Root key fingerprint"), (page.source.fingerprints || []).join("\n\n")]
                ].filter(f => f[1].length > 0)
                delegate: Column {
                    required property var modelData
                    required property int index
                    width: facts.width
                    topPadding: Theme.u(10)
                    bottomPadding: Theme.u(10)
                    spacing: Theme.u(3)
                    Label {
                        text: modelData[0]
                        size: 13
                        weight: 600
                        color: Theme.textSecondary
                    }
                    Label {
                        width: parent.width
                        text: modelData[1]
                        size: 16
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }
        }
    }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(14)
        text: page.source.official ? qsTr("Comes with Wild OS. Wild OS signs every app in it.")
            : page.source.userAdded ? qsTr("You added this source. Its apps are not checked by Wild OS, and the Store shows its name on each of them.")
            : qsTr("Comes with this phone.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: !!page.source.error && page.source.appCount === undefined
        topPadding: Theme.u(8)
        text: page.source.error ? page.source.error.charAt(0).toUpperCase() + page.source.error.slice(1) + "." : ""
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Item { width: 1; height: Theme.u(24); visible: page.source.userAdded === true }
    Button {
        x: Theme.u(16)
        width: parent.width - 2 * x
        visible: page.source.userAdded === true
        text: qsTr("Remove source")
        style: "destructive"
        onClicked: confirm.open = true
    }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: Sources.error.length > 0 && !Sources.busy
        topPadding: Theme.u(10)
        text: Sources.error
        size: 14
        weight: 500
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    overlay: ConfirmSheet {
        id: confirm
        title: qsTr("Remove %1?").arg(page.source.title || "")
        body: page.installed.length === 0
              ? qsTr("Its apps leave the Store. You can add it again at any time.")
              : page.installed.length === 1
              ? qsTr("Its apps leave the Store. The app you got from it stays on this phone with its data, but gets no more updates.")
              : qsTr("Its apps leave the Store. The %1 apps you got from it stay on this phone with their data, but get no more updates.").arg(page.installed.length)
        confirmText: qsTr("Remove source")
        cancelText: qsTr("Keep it")
        busy: Sources.busy
        onConfirmed: Sources.remove(page.name)
    }
}
