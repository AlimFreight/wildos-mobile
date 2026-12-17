import QtQuick
import Wild.Ui
import WildStore
import WildStore.Backend

// The action at the end of an app row (Store board): Get, then Installing
// with the progress filling the button in the accent (tap to stop), then
// Open in the accent, or Update when one is waiting. 36 high, at least 76
// wide, 10 corners. light is the white button on the featured card.
Item {
    id: button
    property var app: ({})
    property bool light: false
    // Kept for callers that set it; the board's button is 36 high.
    property real buttonHeight: 36
    signal openPage()

    readonly property string job: app.job || ""
    readonly property bool working: job.length > 0
    readonly property real progress: app.progress === undefined || app.queued ? -1 : app.progress
    readonly property bool opens: !!app.installed && !app.hasUpdate && !!app.launchable
    readonly property string label: working ? (job === "uninstall" ? qsTr("Removing") : job === "update" ? qsTr("Updating") : qsTr("Installing"))
        : app.installed ? (app.hasUpdate ? qsTr("Update") : app.launchable ? qsTr("Open") : qsTr("View"))
        : qsTr("Get")

    implicitHeight: Theme.u(36)
    implicitWidth: Math.max(Theme.u(76), text.implicitWidth + Theme.u(28))
    Behavior on implicitWidth { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
    Accessible.role: Accessible.Button
    Accessible.name: working ? qsTr("Stop") : label + " " + (app.name || "")

    Rectangle {
        id: ground
        anchors.fill: parent
        radius: Theme.u(10)
        clip: true
        color: button.working ? "#2a2e36"
             : button.light ? "#ffffff"
             : button.opens ? Theme.accent : "#2a2e36"

        // Installing: the accent fills from the left as it goes; before the
        // first progress, a short stretch of it sweeps across.
        Rectangle {
            visible: button.working
            height: parent.height
            width: button.progress >= 0 ? parent.width * Math.max(0.04, button.progress) : parent.width * 0.35
            x: button.progress >= 0 ? 0 : sweep.offset
            color: Theme.accent
            Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        }
        QtObject { id: sweep; property real offset: 0 }
        NumberAnimation {
            target: sweep
            property: "offset"
            from: -ground.width * 0.35
            to: ground.width
            duration: 1100
            loops: Animation.Infinite
            running: button.working && button.progress < 0 && !Theme.reducedMotion
        }
    }

    Label {
        id: text
        anchors.centerIn: parent
        text: button.label
        size: 14
        weight: 700
        color: button.working ? Theme.textPrimary
             : button.light || button.opens ? "#13161b" : Theme.textPrimary
    }

    Pressable {
        anchors.fill: parent
        radius: Theme.u(10)
        washOpacity: button.light ? 0.18 : 0.06
        onClicked: {
            const id = button.app.id
            if (button.working) {
                if (button.job !== "uninstall") Store.cancel(id)
            } else if (!button.app.installed) {
                Store.install(id)
            } else if (button.app.hasUpdate) {
                Store.update(id)
            } else if (button.app.launchable) {
                Store.open(id)
            } else {
                button.openPage()
            }
        }
    }
}
