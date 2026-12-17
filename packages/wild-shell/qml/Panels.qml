import QtQuick
import WildShell
import WildShell.Backend

// Everything that shows in the full-screen overlay: the app launch and close
// animation, notifications, quick controls, recent apps and all apps.
Item {
    id: panels
    property var shell

    readonly property string panel: shell ? shell.panel : "none"
    // The pull-down, open (shade: strip and notifications; controls: the
    // full quick controls) or on its way down under the finger.
    readonly property real pullOpen: !shell ? 0
        : shell.panelPulling === "shade" ? shell.panelDrag
        : (panel === "shade" || panel === "controls" || panel === "editcontrols") ? 1 : 0

    // Scrim behind the pull-down while it comes. It covers the screen and
    // closes with a swipe up, so it takes no taps: a tap on a button would
    // reach it too and close the panel.
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.5)
        opacity: pulldown.shownFraction
    }

    Pulldown {
        id: pulldown
        anchors.fill: parent
        shell: panels.shell
        open: panels.pullOpen
        pulling: !!panels.shell && panels.shell.panelPulling === "shade"
        onCloseRequested: panels.shell.closePanels()
        onEditRequested: panels.shell.panel = "editcontrols"
    }

    // Choosing the pull-down's tiles, over it; Done goes back to it opened
    // out, where every tile shows.
    EditControls {
        anchors.fill: parent
        shown: panels.panel === "editcontrols"
        onDone: panels.shell.panel = "controls"
    }

    Connections {
        target: panels.shell
        function onRecentsEntering() { recents.snapIn = true }
        function onRecentsEntered(appId, from, radius) {
            recents.enter(appId, from, radius, () => {
                if (panels.shell.liveState === "") panels.shell.gestureHome = false
            })
        }
    }
    Recents {
        id: recents
        anchors.fill: parent
        shown: panels.panel === "recents"
        onOpen: (appId) => {
            Windows.activateApp(appId)
            panels.shell.revealApp()
        }
        onAppInfo: (appId) => {
            // Settings comes forward over home once it shows the page.
            const settings = ["org.wildos.Settings", "org.gnome.Settings"].find(id => Apps.installed(id))
            panels.shell.goHome()
            if (settings) panels.shell.expectApp(Apps.appIdFor(settings))
            Apps.openAppInfo(appId)
        }
        onCloseRequested: panels.shell.goHome()
        Connections {
            target: panels.shell
            function onAppOpening(appId) { recents.reopened(appId) }
        }
    }

    // Sized, not anchored: All apps slides in by its own y.
    AllApps {
        id: allApps
        width: parent.width
        height: parent.height
        shown: panels.panel === "apps"
        pull: !!panels.shell && panels.shell.panelPulling === "apps" ? panels.shell.panelDrag : -1
        onLaunch: (key, origin) => panels.shell.openApp(key, origin)
        onCloseRequested: panels.shell.closePanels()
        home: panels.shell ? panels.shell.homeItem : null
    }

    // All apps let go short of opening, or closed, slides back down over
    // home; this window stays up for it until it is gone. Never over an app.
    Binding {
        target: panels.shell
        when: !!panels.shell
        property: "panelLinger"
        value: allApps.visible && panels.panel === "none" && panels.shell.homeShown
    }

    // While a panel covers the screen, the home bar lives in this window
    // (Main.qml hides the separate one): a drag that starts on one surface
    // and moves over another gets wrong positions, because Qt places every
    // layer surface at 0,0.
    BottomEdge {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.barTouch
        shell: panels.shell
        visible: !!panels.shell && panels.shell.panelCovers
        barBottom: panels.panel === "shade" || panels.panel === "controls" || panels.panel === "editcontrols"
                   || panels.panel === "recents" ? 10 : 8
    }

    LaunchCard {
        anchors.fill: parent
        shell: panels.shell
        // The card stays opaque after it has grown into the app; only show
        // it while it is opening or closing, never over another panel.
        visible: panels.panel === "launch" || panels.panel === "close"
        mode: panels.panel === "launch" ? "open" : panels.panel === "close" ? "close" : "none"
        appKey: panels.shell ? panels.shell.launchingApp : ""
        origin: panels.shell ? panels.shell.launchOrigin : Qt.point(0, 0)
        onOpened: panels.shell.revealApp()
        onFailed: panels.shell.cancelLaunch()
        onClosed: panels.shell.closePanels()
    }
}
