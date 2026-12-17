import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// Updates: what is waiting, with Update all, and every app on this phone
// that came from the Store. Same row and button as the front.
Page {
    id: page
    title: qsTr("Updates")
    background: Theme.bgApp

    function openApp(id) { Window.window.push(Qt.resolvedUrl("AppPage.qml"), { appId: id }) }

    // Opening Updates, or pulling it down, checks the repositories again
    // (wild-apps refresh) and compares what they offer with what is installed.
    refreshable: true
    refreshing: Store.refreshing
    onRefresh: Store.refresh()
    Component.onCompleted: Store.refresh()

    readonly property var allJob: Store.allJob
    readonly property bool updatingAll: !!allJob.kind

    Item { width: 1; height: Theme.u(18) }

    // Offline, or the check could not run: say so before anything else.
    StatePanel {
        x: Theme.u(16)
        width: parent.width - 2 * x
        height: implicitHeight
        visible: !Store.online
        icon: "wifiOff"
        title: qsTr("You’re offline")
        body: qsTr("Connect to Wi-Fi or mobile data to check for updates.")
        action: qsTr("Check again")
        busy: Store.refreshing
        onTriggered: Store.refresh()
    }

    Banner {
        x: Theme.u(16)
        width: parent.width - 2 * x
        visible: Store.online && Store.updatesChecked && Store.updateCount === 0 && !page.updatingAll
        tone: "protected"
        title: qsTr("Everything is up to date")
        body: qsTr("Updates for your apps show up here as soon as they are out.")
    }

    Label {
        x: Theme.u(22)
        visible: Store.online && !Store.updatesChecked
        text: qsTr("Checking for updates")
        size: 15
        color: Theme.textSecondary
    }

    // Update all, then the list.
    Column {
        width: parent.width
        visible: Store.updateCount > 0 || page.updatingAll
        spacing: 0

        Item {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: Theme.u(56)
            Button {
                cornerRadius: Theme.u(14)
                anchors.fill: parent
                visible: !page.updatingAll
                text: Store.updateCount === 1 ? qsTr("Update") : qsTr("Update all")
                style: "primary"
                onClicked: Store.updateAll()
            }
            Rectangle {
                anchors.fill: parent
                visible: page.updatingAll
                radius: Theme.u(14)
                color: Theme.controlFill
                Item {
                    height: parent.height
                    width: page.allJob.progress > 0 ? Math.max(height, parent.width * page.allJob.progress) : 0
                    clip: true
                    AccentFill { width: parent.parent.width; height: parent.height; radius: Theme.u(14) }
                }
                Label {
                    anchors.centerIn: parent
                    text: page.allJob.progress >= 0 && !page.allJob.queued
                          ? qsTr("Updating %1%").arg(Math.round(page.allJob.progress * 100)) : qsTr("Waiting")
                    size: 17
                    weight: 700
                    color: page.allJob.progress > 0.5 ? Theme.accentInk : Theme.textPrimary
                }
            }
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            visible: Store.allError.length > 0 && !page.updatingAll
            topPadding: Theme.u(10)
            text: Store.allError
            size: 14
            weight: 500
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
        }

        Item { width: 1; height: Theme.u(14) }

        Repeater {
            model: Store.updates
            delegate: AppRow {
                required property string modelData
                x: Theme.u(18)
                width: page.width - 2 * x
                height: implicitHeight
                appId: modelData
                detail: qsTr("Version %1 to %2, %3").arg(app.version).arg(app.newVersion).arg(Format.size(app.downloadSize))
                onOpenPage: (id) => page.openApp(id)
            }
        }

    }

    // On this phone.
    Item {
        width: parent.width
        height: Theme.u(28) + installedHeading.height + Theme.u(4)
        visible: Store.installed.length > 0
        Label {
            id: installedHeading
            x: Theme.u(22)
            y: Theme.u(28)
            text: qsTr("On this phone")
            size: 20
            weight: 600
            Accessible.role: Accessible.Heading
        }
    }
    Repeater {
        model: Store.installed
        delegate: AppRow {
            required property string modelData
            x: Theme.u(18)
            width: page.width - 2 * x
            height: implicitHeight
            appId: modelData
            detail: [app.version ? qsTr("Version %1").arg(app.version) : "", Format.size(app.installedSize)].filter(s => s.length > 0).join(", ")
            onOpenPage: (id) => page.openApp(id)
        }
    }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: Store.installed.length === 0 && Store.updatesChecked
        topPadding: Theme.u(24)
        text: qsTr("Apps you get from the Store show up here.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
