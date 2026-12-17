import QtQuick
import Wild.Ui
import WildStore
import WildStore.Backend

// The main action on an app page, 56 high with radius 14. Install is the accent gradient
// with its soft violet glow. While a job runs the button becomes a track the
// gradient fills from the left, with the label dark over the fill and light
// over the track, and a stop button beside it. Installed apps get
// Open and Uninstall, or Update and Open when an update is waiting.
Item {
    id: bar
    property var app: ({})
    signal uninstallAsked()

    readonly property string job: app.job || ""
    readonly property bool working: job.length > 0
    readonly property real progress: app.progress === undefined ? -1 : app.progress
    readonly property bool known: progress >= 0 && !app.queued

    implicitHeight: Theme.u(56)

    readonly property string workLabel: {
        if (app.queued) return qsTr("Waiting")
        const pct = known ? " " + Math.round(progress * 100) + "%" : ""
        if (job === "install") return qsTr("Installing") + pct
        if (job === "update") return qsTr("Updating") + pct
        if (job === "uninstall") return qsTr("Uninstalling")
        return ""
    }

    // Not installed: one wide Install button.
    Item {
        anchors.fill: parent
        visible: !bar.working && !bar.app.installed

        Button {
            cornerRadius: Theme.u(14)
            anchors.fill: parent
            text: bar.app.error ? qsTr("Try again") : qsTr("Install")
            style: "primary"
            enabled: !!bar.app.inCatalog
            onClicked: Store.install(bar.app.id)
        }
    }

    // Installed: two buttons.
    Row {
        anchors.fill: parent
        spacing: Theme.u(10)
        visible: !bar.working && !!bar.app.installed

        Button {
            cornerRadius: Theme.u(14)
            width: parent.width - second.width - parent.spacing
            height: parent.height
            text: bar.app.hasUpdate ? qsTr("Update") : bar.app.launchable ? qsTr("Open") : qsTr("Installed")
            style: "primary"
            enabled: !!(bar.app.hasUpdate || bar.app.launchable)
            onClicked: bar.app.hasUpdate ? Store.update(bar.app.id) : Store.open(bar.app.id)
        }
        Button {
            cornerRadius: Theme.u(14)
            id: second
            width: Math.max(implicitWidth, Theme.u(120))
            height: parent.height
            text: bar.app.hasUpdate ? qsTr("Open") : qsTr("Uninstall")
            style: bar.app.hasUpdate ? "secondary" : "destructive"
            enabled: !bar.app.hasUpdate || bar.app.launchable
            onClicked: bar.app.hasUpdate ? Store.open(bar.app.id) : bar.uninstallAsked()
        }
    }

    // Working: progress track and a stop button.
    Item {
        anchors.fill: parent
        visible: bar.working

        Rectangle {
            id: track
            anchors.left: parent.left
            anchors.right: stop.visible ? stop.left : parent.right
            anchors.rightMargin: stop.visible ? Theme.u(10) : 0
            height: parent.height
            radius: Theme.u(14)
            color: Theme.surface2
            Accessible.role: Accessible.ProgressBar
            Accessible.name: bar.workLabel

            Label {
                anchors.centerIn: parent
                text: bar.workLabel
                size: 17
                weight: 700
            }

            Item {
                id: fill
                height: parent.height
                clip: true
                width: bar.known ? Math.max(height, parent.width * bar.progress) : 0
                Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                AccentFill {
                    width: track.width
                    height: track.height
                    radius: Theme.u(14)
                }
                Label {
                    x: (track.width - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    text: bar.workLabel
                    size: 17
                    weight: 700
                    color: Theme.accentInk
                }
            }

            // Before the first progress arrives: a short accent sweep.
            Rectangle {
                id: sweep
                visible: !bar.known
                height: Theme.u(3)
                radius: height / 2
                width: parent.width * 0.25
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(8)
                color: Theme.accent
                opacity: 0.8
                SequentialAnimation on x {
                    running: sweep.visible && !Theme.reducedMotion
                    loops: Animation.Infinite
                    NumberAnimation { from: Theme.u(28); to: track.width - sweep.width - Theme.u(28); duration: 900; easing.type: Easing.InOutSine }
                    NumberAnimation { from: track.width - sweep.width - Theme.u(28); to: Theme.u(28); duration: 900; easing.type: Easing.InOutSine }
                }
            }
        }

        RoundButton {
            id: stop
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: bar.job !== "uninstall"
            size: 56
            radius: Theme.u(14)
            icon: "close"
            iconSize: 20
            Accessible.name: qsTr("Stop")
            onClicked: Store.cancel(bar.app.id)
        }
    }
}
