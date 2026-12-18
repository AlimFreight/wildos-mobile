import QtQuick
import WildShell
import QtQuick.Window
import org.kde.layershell 1.0 as LayerShell
import WildShell.Backend

// The shell's windows and the state that ties them together.
//
// Phoc stacks layer surfaces: Top above apps, Overlay above everything.
//   home      Top, full screen. Shown over the apps when you go home.
//   statusBar Overlay, top edge. Pull down anywhere along it for the
//             pull-down (quick strip and notifications; pull again for the
//             full quick controls). Mapped before the panels and lock, so
//             those cover it when they show.
//   homeBar   Overlay, bottom edge. Tap or swipe up: home. Hold: recent apps.
//   panels    Overlay, full screen, only while a panel or animation shows.
//   banner    Overlay, top, while a new notification pops in.
//   lock      Overlay, full screen.
//
// Phoc stacks surfaces in one layer in the order they were mapped, so the
// other Overlay surfaces are unmapped while the phone is locked. Otherwise a
// swipe on the home bar reaches home and opens All apps over the lock.
QtObject {
    id: root

    // Locked unless the disk PIN was typed just before this session started
    // (System.startUnlocked): one PIN per start, as on Android and iOS.
    property bool locked: !System.startUnlocked
    property bool homeShown: true
    // none, shade (pull-down folded: controls card and notifications),
    // controls (pull-down opened out), editcontrols (choosing its tiles),
    // recents, apps, launch, close
    property string panel: "none"
    property string launchingApp: ""
    property point launchOrigin: Qt.point(0, 0)
    property real panelDrag: 0 // 0..1 while a panel is pulled by the finger
    property string panelPulling: "" // which panel the finger is pulling
    // A panel let go short of opening is still on its way back down.
    property bool panelLinger: false

    readonly property bool appOpen: !homeShown && Windows.count > 0
    // A panel that covers the screen, with its own home bar (Panels.qml).
    readonly property bool panelCovers: panel === "shade" || panel === "controls" || panel === "editcontrols"
                                        || panel === "recents" || panel === "apps"

    readonly property Item homeItem: home
    // First-run setup in front: it is finished, not left. No home, recent
    // apps or pull-down until it closes itself on its last step.
    readonly property bool inSetup: !homeShown && Windows.activeAppId === "org.wildos.Settings.Welcome"
    function goHome() {
        if (inSetup) return
        Keyboard.hide()
        // Home while arranging home: done, as with the Done button.
        home.finishEditing()
        if (panelCovers) {
            panel = "none"
        }
        if (!homeShown) {
            const appId = Windows.activeAppId
            launchOrigin = home.iconCentre(appId)
            launchingApp = appId
            if (WindowControl.available && appId !== "") {
                homeShown = true
                closeLive(appId, launchOrigin)
            } else {
                lastTransition = "card"
                panel = "close"
                homeShown = true
            }
        }
    }

    // Live windows (wild-compositor, D48). With stock Phoc WindowControl is
    // not available and none of this runs: app open and close use the
    // launch card, the swipe home is decided on release, recents shows
    // screenshots.
    property LiveWindow live: LiveWindow {
        screen: Qt.size(homeWindow.width, homeWindow.height - Theme.u(24))
    }
    // "" or what the live window is doing: swipe (under the finger),
    // settle (springing back into place), close (shrinking into its icon).
    property string liveState: ""
    // wildos-perfd keeps apps shown as recent cards from being frozen.
    property Binding perfRecents: Binding {
        target: PerfState
        property: "recentsShowing"
        value: root.panel === "recents"
    }

    // How the last open or close was drawn, for the tests: window or card.
    property string lastTransition: "none"
    // Home is mapped under an app that the finger is pulling away.
    property bool gestureHome: false
    onGestureHomeChanged: homeWindow.visible = homeShown || gestureHome
    onLiveStateChanged: {
        traceState()
        // A close that came while a live window was still settling.
        homeIfBackClosed()
    }
    onLastTransitionChanged: traceState()

    // Shrinks the app window into its icon on home, thrown from the speed
    // the swipe gave it, fading as it goes.
    function closeLive(appId, origin) {
        lastTransition = "window"
        live.take(appId, homeWindow, homeWindow)
        const g = live.geo
        const size = Theme.u(home.iconDesign)
        const s = size / Math.max(1, g.width)
        liveState = "close"
        gestureHome = false
        live.throwTo(origin.x - g.width * s / 2, origin.y - g.height * s / 2, s, size / 2.6, 0,
                     () => {
                        live.release()
                        liveState = ""
                    })
    }

    // The swipe home from the bottom edge, with the live window under the
    // finger: it shrinks as it rises, home grows in behind it, and the
    // release (distance and speed) decides home or back.
    readonly property bool liveSwipeReady: WindowControl.available && !locked && !homeShown && !inSetup
                                           && panel === "none" && Windows.activeAppId !== ""
    property point swipeBase: Qt.point(0, 0)
    function swipeBegin() {
        const catching = live.active && (liveState === "settle" || liveState === "swipe")
        if (!liveSwipeReady && !catching) return false
        const appId = catching ? live.appId : Windows.activeAppId
        live.take(appId, homeWindow, homeBarWindow)
        const g = live.geo
        // Pick up a window that is still moving from where it is.
        swipeBase = Qt.point(live.wx + g.width * live.ws / 2 - (g.x + g.width / 2),
                             -(1 - live.ws) * homeWindow.height)
        liveState = "swipe"
        gestureHome = true
        Compositor.setInputRegion(homeBarWindow, Qt.rect(0, 0, 0, 0))
        return true
    }
    function swipeMove(dx, dy) {
        if (liveState !== "swipe") return
        const g = live.geo
        const H = homeWindow.height
        const t = Math.min(0, swipeBase.y + dy)
        const p = Math.min(1, -t / (H * 0.6))
        const s = 1 - 0.6 * p
        const cx = g.x + g.width / 2 + swipeBase.x + dx
        const bottom = g.y + g.height + t
        live.set(cx - g.width * s / 2, bottom - g.height * s, s, Theme.u(32) * Math.min(1, p * 3), 1)
        home.reveal = p
    }
    // A tap on the bar: home. As a swipe of no distance it fell short of
    // the 24pt a flick needs and sprang back, showing home behind the
    // lifted window for a moment (the wallpaper flash).
    function swipeHome() {
        barInput()
        if (liveState !== "swipe") {
            goHome()
            return
        }
        launchOrigin = home.iconCentre(live.appId)
        launchingApp = live.appId
        homeShown = true
        closeLive(live.appId, launchOrigin)
    }
    // vy in pixels a second, negative upwards.
    function swipeEnd(dy, vy) {
        // First, whatever state the swipe ended in: a bar left taking the
        // whole screen swallows every touch meant for the app.
        barInput()
        if (liveState !== "swipe") return
        // As on a Pixel: a flick up (over 310pt/s, from 24pt of travel) or
        // a swipe past 48pt goes home, however it slows before the finger
        // lifts; recent apps come only from a pause on the way (BottomEdge
        // arms them). Sending slow swipes past 110pt to recent apps, as
        // OxygenOS does, meant most swipes home opened recent apps instead,
        // since a finger slows down just before it lifts.
        const up = -dy
        if ((vy < -Theme.u(310) && up > Theme.u(24)) || up > Theme.u(48)) {
            launchOrigin = home.iconCentre(live.appId)
            launchingApp = live.appId
            homeShown = true
            closeLive(live.appId, launchOrigin)
            return
        }
        const g = live.geo
        liveState = "settle"
        live.throwTo(g.x, g.y, 1, 0, 1, () => {
            live.release()
            liveState = ""
            gestureHome = false
        })
    }
    // Emulator images: the Super key goes home (ShellState grabs it there).
    property Connections homeKey: Connections {
        target: Compositor
        function onAccelerator(name) {
            if (name.startsWith("Super") && !root.locked) root.goHome()
        }
    }

    // Sideways along the home bar: the previous or next app (QuickSwitch.qml).
    readonly property Item homeView: home
    property QuickSwitch quickSwitch: QuickSwitch { shell: root }

    // Swipe up and hold: recent apps take the window over from where the
    // finger has it and carry it into its card. Handing it back first put
    // it full screen for a few frames before it jumped into the card. Home
    // stays mapped under it until recent apps has placed it (Panels.qml).
    signal recentsEntering()
    signal recentsEntered(string appId, rect from, real radius)
    function swipeToRecents() {
        barInput()
        if (!live.active || liveState !== "swipe") {
            gestureHome = false
            showRecents()
            return
        }
        const g = live.geo
        const appId = live.appId
        const from = Qt.rect(live.wx, live.wy, g.width * live.ws, g.height * live.ws)
        const radius = live.wr
        live.forget()
        recentsEntering()
        liveState = ""
        home.reveal = 0
        panel = "recents"
        recentsEntered(appId, from, radius)
    }
    // The home bar takes input only along the bottom edge, except during a
    // swipe, when it takes the whole screen so the finger is never lost.
    function barInput() {
        // Hidden, it keeps one pixel in the corner: an empty region means
        // the whole screen to Qt, and changing the window's flags instead
        // reset the region, so the bar took touches meant for apps.
        if (!homeBarShown) {
            Compositor.setInputRegion(homeBarWindow, Qt.rect(0, homeBarWindow.height - 1, 1, 1))
        } else if (Style.navButtons) {
            Compositor.setInputRegion(homeBarWindow, Qt.rect(0, homeBarWindow.height - Theme.u(48),
                                                             homeBarWindow.width, Theme.u(48)))
        } else if (WindowControl.available) {
            // Over the keyboard the strip shrinks to the indicator itself:
            // the space bar ends 35 points above the edge, and a full-height
            // strip took low taps on it as a swipe home.
            const strip = Keyboard.height > 0 ? Theme.u(16) : Theme.barTouch
            Compositor.setInputRegion(homeBarWindow, Qt.rect(0, homeBarWindow.height - strip,
                                                             homeBarWindow.width, strip))
        }
    }
    property Connections keyboardStrip: Connections {
        target: Keyboard
        function onChanged() { root.barInput() }
    }
    property Connections navMode: Connections {
        target: Style
        function onNavButtonsChanged() { root.barInput() }
    }

    // An app's open window, whether it names its window as its desktop file
    // says or not; "" when it has none.
    function windowOf(appKey) {
        const want = Apps.appIdFor(appKey)
        const desktop = Apps.desktopId(appKey)
        for (const id of Windows.appIds()) {
            if (id === want || Apps.desktopId(id) === desktop) return id
        }
        return ""
    }

    // Android (Waydroid) cannot take the screen turning: its display goes
    // and Android restarts, every Android window with it, which showed as
    // black screens (2026-11-27). So the screen stays upright while an
    // Android app is open or opening. With none open Android stays,
    // frozen, for an hour, so the next one opens at once rather than
    // after a 40 s start; an app that wants the screen turned in that time
    // stops it first (RotateButton), and it stops by itself after that.
    readonly property bool androidOpen: (Windows.count, Windows.activeAppId,
                                         Windows.appIds().some(id => id.startsWith("waydroid.")))
                                        || (panel === "launch" && launchingApp.startsWith("waydroid."))
    // Android may still be running: nothing may turn the screen yet.
    readonly property bool androidHolding: androidOpen || androidStop.running || androidStopping.running
    // Android runs only while one of its apps is in front with the screen
    // on, as native apps are frozen once left; 10 s later it is paused,
    // and it carries on the moment one comes back. An Android app in Recent
    // apps kept it running at full speed with the screen off.
    // Home shown counts as not in front: the last app stays the active
    // window under it.
    readonly property bool androidInFront: Power.screenOn
                                           && ((!homeShown && (Windows.activeAppId || "").startsWith("waydroid."))
                                               || (panel === "launch" && launchingApp.startsWith("waydroid.")))
    onAndroidInFrontChanged: {
        if (androidInFront) {
            androidPause.stop()
            Apps.freezeAndroid(false)
        } else if (androidOpen) {
            androidPause.restart()
        }
    }
    property Timer androidPause: Timer {
        interval: 10000
        onTriggered: if (!root.androidInFront) Apps.freezeAndroid(true)
    }
    onAndroidOpenChanged: if (androidOpen) androidStop.stop(); else if (Apps.androidAvailable()) androidStop.restart()
    property Timer androidStop: Timer {
        interval: 3600000
        // A shell started while Android may be running stops it in time too.
        running: Apps.androidAvailable() && !root.androidOpen
        onTriggered: root.stopAndroidNow()
    }
    // Long enough for Android to have stopped before the screen turns.
    property Timer androidStopping: Timer { interval: 4000 }
    function stopAndroidNow() {
        if (androidOpen) return
        // Stopping first: for a moment with neither timer running, a turn
        // waiting on Android went ahead while it still ran.
        androidStopping.restart()
        androidStop.stop()
        androidPause.stop()
        // Stopped as it runs: a frozen container does not stop cleanly.
        Apps.freezeAndroid(false)
        Apps.stopAndroid()
    }

    // start, if given, starts the app instead of a plain launch (Settings
    // at one of its pages).
    signal appOpening(string appId)
    function openApp(appKey, origin, start) {
        if (Focus.paused(Apps.desktopId(appKey))) {
            Focus.tellPaused(Apps.desktopId(appKey), Apps.name(appKey))
            return
        }
        HomeLayout.opened(Apps.desktopId(appKey))
        live.release()
        liveState = ""
        lastTransition = "card"
        // A frozen app thaws while the card grows, not after.
        PerfState.opening(Apps.appIdFor(appKey))
        launchOrigin = origin
        launchingApp = appKey
        panel = "launch"
        const running = windowOf(appKey)
        if (running !== "") appOpening(running)
        if (running === "" || !Windows.activateApp(running)) {
            if (start) start()
            else Apps.launch(appKey)
        }
    }

    // The launch card ends every opening (LaunchCard: revealed, or failed
    // after its own timeout). Once it did neither: Settings, already
    // running, left the shell in "launch" for good on the 6T (2026-12-07),
    // home dimmed behind it and every gesture dead. Whatever stalls the card,
    // the opening ends here: the app if it has a window, home if not.
    property Timer launchWatchdog: Timer {
        interval: root.launchingApp.startsWith("waydroid.") ? 80000 : 10000
        running: root.panel === "launch"
        onTriggered: {
            if (root.panel !== "launch") return
            console.warn("launch of", root.launchingApp, "never finished, ending it")
            if (root.windowOf(root.launchingApp) !== "") {
                root.revealApp()
            } else {
                root.panel = "none"
                root.homeShown = true
            }
        }
    }

    // Called by the launch animation once it has finished growing.
    function revealApp() {
        // With no gesture under way nothing may keep home mapped: home is
        // above the apps and would cover the one just opened.
        if (liveState === "") gestureHome = false
        homeShown = false
        panel = "none"
        // Home and the panels are unmapped first (above), so handing the
        // window back shows the app, never a frame of home.
        if (live.active && liveState === "") live.release()
    }

    // Home never went away during the launch, so shrinking the card back into
    // the icon is all it takes.
    function cancelLaunch() {
        if (panel === "launch") panel = "close"
    }

    // Over an app, its window shrinks from full screen into its card.
    function showRecents() {
        if (inSetup) return
        Keyboard.hide()
        const appId = Windows.activeAppId
        const over = WindowControl.available && !homeShown && panel === "none" && liveState === "" && appId !== ""
        panel = "recents"
        if (over) recentsEntered(appId, live.geometryFor(appId), 0)
    }
    function closePanels() { panel = "none" }

    function lock() {
        home.finishEditing()
        if (live.active) {
            live.release()
            liveState = ""
            gestureHome = false
            barInput()
        }
        panel = "none"
        locked = true
    }

    onLockedChanged: {
        if (locked) Sounds.locked()
        System.setLocked(locked)
        ScreenSaver.locked = locked
        traceState()
        if (!locked && mappedWhileLocked !== "") {
            const appId = mappedWhileLocked
            mappedWhileLocked = ""
            if (Windows.hasApp(appId)) Qt.callLater(() => surface(appId))
        }
    }

    // Unmapping home lets the app underneath take touches and focus.
    onHomeShownChanged: {
        homeWindow.visible = homeShown || gestureHome
        traceState()
    }

    // The picture of the phone in the computer's Phone widget: the home
    // screen, kept fresh while it sits quietly on screen (at most every
    // 5 minutes); the phone link sends it each time the computer connects.
    // Never an app, the lock screen or a panel.
    readonly property bool homeQuiet: homeShown && !locked && panel === "none" && Power.screenOn
                                      && !home.editing && Windows.activeAppId === ""
    property real lastPreview: 0
    property Timer previewTimer: Timer {
        interval: 2500
        running: root.homeQuiet
        onTriggered: {
            if (Date.now() - root.lastPreview < 5 * 60 * 1000) return
            root.lastPreview = Date.now()
            Screenshot.preview(270)
        }
    }

    // One line per change of what is on screen, for the tests and for
    // reading back what the phone showed when a bug happened.
    property bool traceReady: false
    property LoggingCategory stateLog: LoggingCategory {
        name: "wild.shell.state"
        defaultLogLevel: LoggingCategory.Info
    }
    function traceState() {
        // A change during start-up comes before the category is set up.
        if (!traceReady) return
        console.info(stateLog, "locked=" + locked + " home=" + homeShown + " panel=" + panel
                     + " app=" + Windows.activeAppId + " hud=" + volumeHud.showing
                     + " prompt=" + Permissions.pending + " notifications=" + Notifications.count
                     + " windows=" + Windows.count
                     + " edit=" + home.editing + " menu=" + (home.menuApp || "none")
                     + " homeApps=" + home.pages.map(p => p.join(",")).join("|")
                     + " grid=" + home.gridTopPx
                     + " wc=" + WindowControl.available + " live=" + (liveState || "none")
                     + " transition=" + lastTransition
                     + " stage=" + lockScreen.stage + " pin=" + lockScreen.pinLength
                     + " wait=" + lockScreen.waitLeft
                     + " fp=" + lockScreen.fpState + " fpFails=" + lockScreen.fpFailures)
    }
    property Connections lockTrace: Connections {
        target: lockScreen
        // Later: the lock screen is built before the logging category.
        function onStageChanged() { Qt.callLater(root.traceState) }
        function onPinLengthChanged() { Qt.callLater(root.traceState) }
        function onWaitingChanged() { Qt.callLater(root.traceState) }
        function onFpStateChanged() { Qt.callLater(root.traceState) }
        function onFpFailuresChanged() { Qt.callLater(root.traceState) }
    }
    property Connections homeTrace: Connections {
        target: home
        function onEditingChanged() { root.traceState() }
        function onMenuAppChanged() { root.traceState() }
        function onPagesChanged() { root.traceState() }
        function onGridTopPxChanged() { root.traceState() }
    }
    onPanelChanged: {
        traceState()
        panelsInput()
    }

    // While a pull (the pull-down from the top edge or home, All apps from
    // home) is under way, the panels surface lets the finger through to it;
    // so does a panel let go that is only sliding away, so the next touch
    // is not lost to it.
    onPanelPullingChanged: panelsInput()
    onPanelLingerChanged: panelsInput()
    function panelsInput() {
        if (!panelsWindow.visible) return
        const through = panelPulling !== "" || (panel === "none" && panelLinger)
        Compositor.setInputRegion(panelsWindow, through ? Qt.rect(-1, -1, 1, 1) : Qt.rect(0, 0, 0, 0))
    }
    // A new window that appears without the shell opening it (an app
    // started by another, an autostart) brings itself out from behind home
    // with the usual opening motion.
    // An app the shell asked to come forward (App info opens Settings,
    // which may be the very app home is covering).
    property string expectedApp: ""
    property Timer expectTimer: Timer { interval: 10000; onTriggered: root.expectedApp = "" }
    function expectApp(appId) {
        expectedApp = appId
        expectTimer.restart()
    }
    // A window that maps while the phone is locked (the welcome, which the
    // session starts) comes forward once it is unlocked.
    property string mappedWhileLocked: ""
    function surface(appId) {
        if (locked && appId !== "") {
            mappedWhileLocked = appId
            return
        }
        if (!homeShown || appId === "" || panel !== "none") return
        if (appId === expectedApp) expectedApp = ""
        launchOrigin = Qt.point(homeWindow.width / 2, homeWindow.height / 2)
        launchingApp = appId
        panel = "launch"
    }
    property Connections surfacing: Connections {
        target: Windows
        function onAppMapped(appId) { root.surface(appId) }
        function onActiveChanged() {
            const id = Windows.activeAppId
            // Phoc hands focus back to some window whenever a shell surface
            // goes away, so focus alone says nothing; only an app the shell
            // asked for comes forward this way.
            if (id !== "" && id === root.expectedApp) root.surface(id)
            root.homeIfNothingOpen()
        }
        function onCountChanged() {
            root.homeIfBackClosed()
            root.homeIfNothingOpen()
        }
    }
    // An app closing itself (the welcome finishing, a crash, its own quit
    // button) must never leave the screen black: with no window left and home
    // hidden, home comes back, as on any phone. Focus alone is no guide, since
    // Phoc moves it to shell surfaces such as the keyboard.
    // Back on an app's first page closes it; that goes home, as Android
    // does, rather than showing whichever app Phoc happens to focus next.
    // The app Back was just sent to, and when.
    property string backTarget: ""
    property real backSentAt: 0
    property Connections backSent: Connections {
        target: WindowControl
        function onBackSent(key, appId) {
            root.backTarget = appId
            root.backSentAt = Date.now()
        }
    }
    function homeIfBackClosed() {
        if (backTarget === "" || Windows.hasApp(backTarget)) return
        if (Date.now() - backSentAt > 2000) {
            backTarget = ""
            return
        }
        // Wait for a live window to settle; onLiveStateChanged comes back.
        if (liveState !== "") return
        console.info(backCloseLog, "closed by Back:", backTarget, "home:", !homeShown && !locked && panel === "none")
        backTarget = ""
        if (!homeShown && !locked && panel === "none") {
            homeShown = true
            homeFadeIn.restart()
        }
    }
    property LoggingCategory backCloseLog: LoggingCategory { name: "wild.shell.backclose"; defaultLogLevel: LoggingCategory.Info }
    function homeIfNothingOpen() {
        if (!homeShown && !locked && panel === "none" && liveState === ""
                && Windows.count === 0) {
            homeShown = true
            homeFadeIn.restart()
        }
    }
    // An app that closes itself (the welcome's last step, say) leaves black
    // behind it; home fades in over that rather than cutting in.
    property NumberAnimation homeFadeIn: NumberAnimation {
        target: home; property: "opacity"; from: 0; to: 1
        duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve
    }
    property Connections activeTrace: Connections {
        target: Windows
        function onActiveChanged() { root.traceState() }
        function onCountChanged() { root.traceState() }
    }
    property Connections countTrace: Connections {
        target: Notifications
        function onCountChanged() { root.traceState() }
    }

    property Connections screensaver: Connections {
        target: ScreenSaver
        function onLockedChanged() { if (ScreenSaver.locked) root.lock() }
    }

    property Window homeWindow: Window {
        id: homeWindow
        visible: false
        color: "transparent"
        title: "wild-shell home"
        LayerShell.Window.scope: "wild-home"
        LayerShell.Window.layer: LayerShell.Window.LayerTop
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Home {
            id: home
            anchors.fill: parent
            shell: root
        }
        // As on Android: in the corner until the next restart.
        Text {
            visible: Power.safeMode
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.u(16)
            anchors.bottomMargin: Theme.u(34)
            text: qsTr("Safe mode")
            color: Theme.textPrimary
            opacity: 0.8
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(14)
            font.weight: Theme.weight(Font.DemiBold)
        }
    }

    property Window panelsWindow: Window {
        id: panelsWindow
        // Locked, only the pull-down, and only with Settings > Lock screen
        // > Show controls on.
        visible: (!root.locked || (Style.lockControls && (root.panel === "shade" || root.panel === "controls"
                                                           || root.panelPulling === "shade")))
                 && (root.panel !== "none" || root.panelDrag > 0 || root.panelLinger)
        color: "transparent"
        title: "wild-shell panels"
        LayerShell.Window.scope: "wild-panels"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityOnDemand
        onVisibleChanged: if (visible) root.panelsInput()

        Panels {
            anchors.fill: parent
            shell: root
        }
    }

    property Window statusWindow: Window {
        id: statusWindow
        visible: !root.locked
        color: "transparent"
        title: "wild-shell status"
        // The whole screen, taking input only along the top edge until a
        // pull starts (TopEdge.takeScreen). Set again on every map: Qt makes
        // a new surface each time the window is shown.
        height: Screen.height
        onVisibleChanged: if (visible) Compositor.setInputRegion(statusWindow, Qt.rect(0, 0, width, Theme.u(32)))
        LayerShell.Window.scope: "wild-status"
        LayerShell.Window.layer: root.fullscreenApp ? LayerShell.Window.LayerTop : LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft
                                   | LayerShell.Window.AnchorRight
        // The status bar lies over apps, as on every board; apps keep
        // clear of it themselves, so it reserves no space.
        LayerShell.Window.exclusionZone: 0
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        TopEdge {
            anchors.fill: parent
            shell: root
        }
    }

    // A fullscreen app in front: the bars move down to the Top layer, which
    // Phoc keeps off fullscreen windows until an edge is swiped, so nothing
    // of the shell's sits over the app and the compositor can scan it out
    // directly. While locked they are unmapped as before (see above).
    readonly property bool fullscreenApp: !homeShown && panel === "none" && Windows.activeFullscreen

    // The bar is hidden in place, never unmapped: its surface reserves the
    // strip apps are laid out above, and unmapping it gave every app the
    // whole screen and then took it back. Native apps redraw; Android
    // (Waydroid) rebuilt its display and every Android window each time,
    // a black flash on Recent apps, the lock screen and prompts.
    readonly property bool homeBarShown: !locked && !panelCovers && !Permissions.pending && !inSetup
    onHomeBarShownChanged: barInput()
    property Window homeBarWindow: Window {
        id: homeBarWindow
        visible: true
        color: "transparent"
        title: "wild-shell home bar"
        // With live windows the bar's surface covers the screen, taking
        // input only along the bottom edge until a swipe starts (barInput):
        // a finger that leaves a short surface is lost to it, on Phoc.
        height: WindowControl.available ? Screen.height : Theme.barTouch
        onHeightChanged: root.barInput()
        onVisibleChanged: if (visible) root.barInput()
        LayerShell.Window.scope: "wild-homebar"
        LayerShell.Window.layer: root.fullscreenApp ? LayerShell.Window.LayerTop : LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft
                                   | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: Style.navButtons ? Theme.u(48) : Theme.u(24)
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        // The bar's reserved band sits below every app window, where the
        // screen behind is black: right under a dark app, a black stripe
        // under a light one. Filled with the apps' ground instead.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Style.navButtons ? Theme.u(48) : Theme.u(24)
            visible: root.homeBarShown && root.appOpen && root.panel === "none" && !Theme.dark
                     && !Apps.alwaysDark(Windows.activeAppId)
            color: Theme.bgApp
        }
        BottomEdge {
            anchors.fill: parent
            visible: root.homeBarShown && !Style.navButtons
            shell: root
        }
        // Settings > System > Gestures > Navigation > 3-button: Back, Home
        // and Recent apps along the bottom instead of the swipe up.
        Row {
            visible: root.homeBarShown && Style.navButtons
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(48)
            spacing: Theme.u(56)
            Repeater {
                model: [
                    { name: qsTr("Back"), path: "M15 5l-8 7 8 7z" },
                    { name: qsTr("Home"), path: "M12 5a7 7 0 1 1 0 14a7 7 0 1 1 0 -14z" },
                    { name: qsTr("Recent apps"), path: "M6 6h12v12H6z" }
                ]
                delegate: Item {
                    id: navKey
                    required property var modelData
                    required property int index
                    width: Theme.u(64)
                    height: Theme.u(48)
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Glyph {
                        anchors.centerIn: parent
                        size: Theme.u(20)
                        color: root.appOpen && !Theme.dark && !Apps.alwaysDark(Windows.activeAppId) ? "#1c1f25" : Theme.wallText
                        path: navKey.modelData.path
                    }
                    TapHandler {
                        onTapped: {
                            Haptics.tick()
                            if (navKey.index === 0) WindowControl.sendBack()
                            else if (navKey.index === 1) root.goHome()
                            else root.showRecents()
                        }
                    }
                }
            }
        }
        // Back from the side edges (wild-compositor only), drawn here as
        // this window covers the screen there.
        BackGesture {
            anchors.fill: parent
            visible: root.homeBarShown
            shell: root
        }
    }

    property Window bannerWindow: Window {
        id: bannerWindow
        visible: banner.showing && !root.locked
        color: "transparent"
        title: "wild-shell banner"
        height: Theme.u(132)
        LayerShell.Window.scope: "wild-banner"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft
                                   | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Banner {
            id: banner
            anchors.fill: parent
            onOpenShade: if (!root.inSetup) root.panel = "shade"
            onOpenApp: (appKey, running) => {
                if (root.inSetup) return
                if (!running || root.windowOf(appKey) !== "") root.openApp(appKey, Qt.point(bannerWindow.width / 2, Theme.u(52)))
            }
        }
    }

    // Turning the phone with rotation locked: a small rotate button in the
    // bottom corner for a few seconds (RotateButton.qml).
    property Window rotateWindow: Window {
        id: rotateWindow
        visible: rotateButton.shown
        color: "transparent"
        title: "wild-shell rotate"
        width: Theme.u(44 + 16)
        height: Theme.u(44 + 16 + 24)
        LayerShell.Window.scope: "wild-rotate"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        RotateButton {
            id: rotateButton
            anchors.fill: parent
            shell: root
        }
    }

    // The white spot under a finger on the 6T's optical sensor, whose panel
    // has no bright circle of its own. Mapped only while the finger is down,
    // so it lands above every other surface, the lock screen included; it
    // takes no input, the touch belongs to the bridge and the screen below.
    property Window fingerprintSpotWindow: Window {
        id: spotWindow
        readonly property real scale: Fingerprint.panelWidth > 0 ? Screen.width / Fingerprint.panelWidth : 0
        readonly property real spotR: Fingerprint.sensorRadius * scale * 1.15
        visible: Fingerprint.drawSpot && Fingerprint.finger && Fingerprint.hasSensor && scale > 0
        color: "transparent"
        title: "wild-shell fingerprint spot"
        flags: Qt.WindowTransparentForInput
        height: Math.max(1, (Fingerprint.panelHeight - Fingerprint.sensorY) * scale + spotR + Theme.u(4))
        LayerShell.Window.scope: "wild-fingerprint-spot"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft
                                   | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Rectangle {
            x: Fingerprint.sensorX * spotWindow.scale - width / 2
            y: spotWindow.height - (Fingerprint.panelHeight - Fingerprint.sensorY) * spotWindow.scale - height / 2
            width: spotWindow.spotR * 2
            height: width
            radius: width / 2
            color: "white"
        }
    }

    // Settings > Accessibility > Accessibility menu: its button, and the
    // grid when open. Only the button takes touches until it is open.
    property Window a11yMenuWindow: Window {
        id: a11yMenuWindow
        visible: Style.a11yMenu && !root.locked
        color: "transparent"
        title: "wild-shell accessibility menu"
        LayerShell.Window.scope: "wild-a11y-menu"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
        function input() {
            Compositor.setInputRegion(a11yMenuWindow, a11yMenu.open ? Qt.rect(0, 0, width, height) : a11yMenu.buttonRect)
        }
        onVisibleChanged: if (visible) input()
        onHeightChanged: input()
        AccessibilityMenu {
            id: a11yMenu
            anchors.fill: parent
            shell: root
            onOpenChanged: a11yMenuWindow.input()
        }
    }

    // Settings > Accessibility > Magnification: a button at the bottom left
    // that steps the magnification 1, 2, 3 times and back; two fingers move
    // round the magnified screen (wild-zoom.c in the compositor).
    property real zoomLevel: 1
    onZoomLevelChanged: ScreenColour.setZoom(zoomLevel, Style.magnifierFollow)
    property Connections zoomStyle: Connections {
        target: Style
        function onChanged() {
            if (!Style.magnifier) root.zoomLevel = 1
            else ScreenColour.setZoom(root.zoomLevel, Style.magnifierFollow)
        }
    }
    property Window magnifierWindow: Window {
        id: magnifierWindow
        visible: Style.magnifier && !root.locked
        color: "transparent"
        title: "wild-shell magnifier"
        width: Theme.u(16 + 60)
        height: Theme.u(60 + 80)
        LayerShell.Window.scope: "wild-magnifier"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
        // Only the button takes touches; the rest of the window is clear.
        onVisibleChanged: if (visible) Compositor.setInputRegion(magnifierWindow, Qt.rect(Theme.u(16), 0, Theme.u(60), Theme.u(60)))
        Rectangle {
            x: Theme.u(16)
            width: Theme.u(60)
            height: width
            radius: width / 2
            color: Theme.accent
            opacity: 0.92
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Magnification")
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(26)
                color: "#13161b"
                path: "M11 4a7 7 0 1 1 0 14a7 7 0 1 1 0-14zM16 16l5 5M8 11h6M11 8v6"
            }
            Text {
                visible: root.zoomLevel > 1
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: Theme.u(4)
                text: root.zoomLevel + "×"
                color: "#13161b"
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(11)
                font.weight: Theme.weight(Font.DemiBold)
            }
            TapHandler {
                onTapped: {
                    Haptics.tick()
                    root.zoomLevel = root.zoomLevel >= 3 ? 1 : root.zoomLevel + 1
                }
            }
        }
    }

    // Bubbles: a message in a conversation floats as its app's icon over
    // everything, one per app with how many are waiting. Dragged, it stays
    // where it is let go at the nearer edge; tapped, it opens the
    // conversation; dropped on the cross at the bottom, it goes.
    property var bubbles: []
    property Connections bubbleArrivals: Connections {
        target: Notifications
        enabled: Style.bubbles
        function onArrived(id, appName, appIcon, summary, body) {
            if (!Notifications.isConversation(id)) return
            const app = Notifications.appOf(id) || appName
            const list = root.bubbles.filter(b => b.app !== app)
            const old = root.bubbles.find(b => b.app === app)
            list.push({ app: app, name: appName, icon: appIcon, id: id, count: old ? old.count + 1 : 1 })
            root.bubbles = list.slice(-4)
        }
    }
    property Window bubbleWindow: Window {
        id: bubbleWindow
        visible: Style.bubbles && root.bubbles.length > 0 && !root.locked
        color: "transparent"
        title: "wild-shell bubbles"
        LayerShell.Window.scope: "wild-bubbles"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
        property real bx: width - Theme.u(72)
        property real by: Theme.u(160)
        property bool dragging: false
        readonly property real size: Theme.u(56)
        function region() {
            if (!visible) return
            Compositor.setInputRegion(bubbleWindow, dragging ? Qt.rect(0, 0, width, height)
                                                             : Qt.rect(bx, by, size, size + Theme.u(14) * (root.bubbles.length - 1)))
        }
        onVisibleChanged: region()
        onBxChanged: region()
        onByChanged: region()
        onDraggingChanged: region()
        onWidthChanged: region()

        Rectangle {
            id: bin
            visible: bubbleWindow.dragging
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(60)
            width: Theme.u(60)
            height: width
            radius: width / 2
            color: Qt.rgba(0, 0, 0, 0.55)
            border.color: "white"
            border.width: Theme.u(1.5)
            readonly property bool over: Math.hypot(bubbleWindow.bx + bubbleWindow.size / 2 - (x + width / 2),
                                                    bubbleWindow.by + bubbleWindow.size / 2 - (y + height / 2)) < Theme.u(70)
            scale: over ? 1.2 : 1
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(24)
                color: "white"
                path: "M6 6l12 12M18 6L6 18"
            }
        }

        Repeater {
            model: root.bubbles
            Item {
                required property var modelData
                required property int index
                readonly property int fromTop: root.bubbles.length - 1 - index
                x: bubbleWindow.bx
                y: bubbleWindow.by + Theme.u(14) * index
                z: index
                width: bubbleWindow.size
                height: width
                Behavior on x { enabled: (!bubbleWindow.dragging) && !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
                AppIcon {
                    anchors.fill: parent
                    size: parent.width
                    source: modelData.icon.startsWith("qrc:/qt/qml/WildShell/assets/icons/") ? modelData.icon : Apps.icon(modelData.name)
                }
                Rectangle {
                    visible: modelData.count > 1
                    anchors.right: parent.right
                    anchors.top: parent.top
                    width: Math.max(height, countText.implicitWidth + Theme.u(8))
                    height: Theme.u(20)
                    radius: height / 2
                    color: Theme.accent
                    Text {
                        id: countText
                        anchors.centerIn: parent
                        text: modelData.count
                        color: "#13161b"
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(11)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                }
            }
        }
        MouseArea {
            x: bubbleWindow.dragging ? 0 : bubbleWindow.bx
            y: bubbleWindow.dragging ? 0 : bubbleWindow.by
            width: bubbleWindow.dragging ? bubbleWindow.width : bubbleWindow.size
            height: bubbleWindow.dragging ? bubbleWindow.height : bubbleWindow.size + Theme.u(14) * (root.bubbles.length - 1)
            property point start
            property point origin
            property bool moved: false
            onPressed: (m) => {
                const p = mapToItem(null, m.x, m.y)
                start = p
                origin = Qt.point(bubbleWindow.bx, bubbleWindow.by)
                moved = false
            }
            onPositionChanged: (m) => {
                const p = mapToItem(null, m.x, m.y)
                if (!moved && Math.hypot(p.x - start.x, p.y - start.y) > Theme.u(8)) {
                    moved = true
                    bubbleWindow.dragging = true
                }
                if (moved) {
                    bubbleWindow.bx = origin.x + p.x - start.x
                    bubbleWindow.by = Math.max(0, Math.min(bubbleWindow.height - bubbleWindow.size, origin.y + p.y - start.y))
                }
            }
            onReleased: {
                if (!moved) {
                    const top = root.bubbles[root.bubbles.length - 1]
                    root.bubbles = root.bubbles.slice(0, -1)
                    Notifications.activate(top.id)
                    return
                }
                if (bin.over) {
                    Haptics.tick()
                    root.bubbles = []
                }
                bubbleWindow.dragging = false
                bubbleWindow.bx = bubbleWindow.bx + bubbleWindow.size / 2 < bubbleWindow.width / 2
                                  ? Theme.u(16) : bubbleWindow.width - bubbleWindow.size - Theme.u(16)
            }
        }
    }

    // The always-on display: black, with the time, the date and how many
    // notifications wait, moved a few pixels each minute so no pixel of the
    // panel is lit for long. A tap wakes the phone to the lock screen.
    property Window aodWindow: Window {
        id: aodWindow
        visible: Power.aod
        color: "black"
        title: "wild-shell always-on display"
        LayerShell.Window.scope: "wild-aod"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
        property int shift: 0
        Timer {
            interval: 60000
            repeat: true
            running: aodWindow.visible
            onTriggered: aodWindow.shift = (aodWindow.shift + 1) % 5
        }
        Column {
            x: (parent.width - width) / 2 + (aodWindow.shift - 2) * Theme.u(3)
            y: parent.height * 0.28 + (aodWindow.shift % 3 - 1) * Theme.u(3)
            spacing: Theme.u(6)
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Clock.time
                color: "#d8dbe2"
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(72)
                font.weight: Theme.weight(Font.Light)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Clock.date
                color: "#9aa0ab"
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(16)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: Notifications.count > 0
                text: qsTr("%n notification(s)", "", Notifications.count)
                color: "#9aa0ab"
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(14)
            }
        }
        TapHandler { onTapped: Power.turnScreenOn() }
    }

    // An emergency alert (cell broadcast), over everything, the lock screen
    // too, until OK. It lights the screen.
    property Window alertWindow: Window {
        id: alertWindow
        visible: EmergencyAlerts.current.title !== undefined
        color: "transparent"
        title: "wild-shell emergency alert"
        onVisibleChanged: if (visible && !Power.screenOn) Power.turnScreenOn()
        LayerShell.Window.scope: "wild-alert"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.6)
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width - Theme.u(40)
            height: alertColumn.height + Theme.u(48)
            radius: Theme.u(28)
            color: "#1c1f25"
            Column {
                id: alertColumn
                x: Theme.u(24)
                y: Theme.u(24)
                width: parent.width - Theme.u(48)
                spacing: Theme.u(14)
                Row {
                    spacing: Theme.u(10)
                    Glyph {
                        anchors.verticalCenter: parent.verticalCenter
                        size: Theme.u(26)
                        color: EmergencyAlerts.current.level === "test" ? Theme.wallText : "#ff8a80"
                        path: "M10.3 3.9L1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0zM12 9v4M12 17h.01"
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: EmergencyAlerts.current.title || ""
                        color: Theme.wallText
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(22)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                }
                Flickable {
                    width: parent.width
                    height: Math.min(alertText.implicitHeight, alertWindow.height * 0.5)
                    contentHeight: alertText.implicitHeight
                    clip: true
                    Text {
                        id: alertText
                        width: parent.width
                        text: EmergencyAlerts.current.text || ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: Theme.wallText
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(17)
                    }
                }
                Rectangle {
                    width: parent.width
                    height: Theme.u(52)
                    radius: Theme.u(16)
                    color: Theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("OK")
                        color: "#13161b"
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(17)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                    TapHandler { onTapped: EmergencyAlerts.dismiss() }
                }
            }
        }
    }

    // The volume HUD, at the right edge. Only the HUD itself takes touches.
    property Window hudWindow: Window {
        id: hudWindow
        visible: volumeHud.needed
        color: "transparent"
        title: "wild-shell volume"
        // Full width for the opened-out panel and its dim; the input region
        // keeps the rest of the screen the app's while it is a bar.
        LayerShell.Window.scope: "wild-volume"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
        onVisibleChanged: if (visible) Compositor.setInputRegion(hudWindow, volumeHud.inputRect)

        VolumeHud {
            id: volumeHud
            anchors.fill: parent
            locked: root.locked
            compact: root.locked && lockScreen.stage === "pin"
            // The camera in front takes the volume keys as its shutter.
            cameraApp: root.buttons.overLockShown && root.buttons.overLockApp === root.buttons.secureCameraId
                       ? root.buttons.secureCameraId
                       : !root.locked && !root.homeShown && root.panel === "none"
                         && Windows.activeAppId === "org.wildos.Camera" ? "org.wildos.Camera" : ""
            onInputRectChanged: Compositor.setInputRegion(hudWindow, inputRect)
            onCameraAppChanged: Power.cameraInFront = cameraApp !== ""
            onShowingChanged: root.traceState()
            onOpenSettings: {
                for (const id of ["org.wildos.Settings", "org.gnome.Settings"]) {
                    if (Apps.installed(id)) { Apps.launch(id); break }
                }
            }
        }
    }

    // The permission prompt, over the app that asked. It waits for unlock.
    property Window promptWindow: Window {
        id: promptWindow
        visible: !root.locked && permissionPrompt.needed
        color: "transparent"
        title: "wild-shell permission"
        LayerShell.Window.scope: "wild-prompt"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityOnDemand

        PermissionPrompt {
            id: permissionPrompt
            anchors.fill: parent
            onShownChanged: root.traceState()
        }
    }

    // The paired computer asking for approval (the phone as its security
    // key). Over the lock screen too: mapped after it, so it sits on top.
    property Window approveWindow: Window {
        id: approveWindow
        visible: approveSheet.needed
        color: "transparent"
        title: "wild-shell approve"
        LayerShell.Window.scope: "wild-approve"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityOnDemand

        ApproveSheet {
            id: approveSheet
            anchors.fill: parent
            onShownChanged: {
                // A request lights the screen, as a call does.
                if (shown && !Power.screenOn) Power.turnScreenOn()
                root.traceState()
            }
        }
    }

    property Window lockWindow: Window {
        id: lockWindow
        visible: false
        color: "transparent"
        title: "wild-shell lock"
        LayerShell.Window.scope: "wild-lock"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive

        LockScreen {
            id: lockScreen
            anchors.fill: parent
            shell: root
            active: root.locked
            onUnlocked: root.locked = false
            onLeaving: home.arriveFromLock()
            onCameraRequested: root.buttons.openCamera()
            onEmergencyRequested: root.buttons.openEmergency()
        }
    }

    // The dim before the screen goes off (behaviour spec: 30% over 400 ms,
    // back in 150 ms). A phone lowers its backlight (System.setDimmed); the
    // VM has none, so a dark layer stands in for it. Either way this layer
    // takes the touch that undims, so it only wakes the screen and never
    // presses anything in the app below.
    property bool dimTouched: false
    // Woken by a tap (Power.tapWoke): a touch that starts in the next moment
    // is that same tap, and goes nowhere either.
    property bool tapWaking: false
    property Timer tapWakeTimer: Timer { interval: 500; onTriggered: root.tapWaking = false }
    property Connections tapWake: Connections {
        target: Power
        function onTapWoke() {
            root.tapWaking = true
            root.tapWakeTimer.restart()
        }
    }
    // Night Light's schedule: sunset to sunrise at the time zone's city, or
    // the hours picked (22:00 to 07:00 until then).
    // Battery saver's schedule (on at a level, off when charged) is the
    // wild-power-saver user service's; the shell only shows and flips the
    // profile, so two owners never fight over it.
    property bool wasCharging: System.charging
    property Connections chargingSound: Connections {
        target: System
        function onBatteryChanged() {
            if (System.charging && !root.wasCharging) Sounds.charging()
            root.wasCharging = System.charging
        }
    }

    // Screen recording from its tile: the pull-down closes and has gone
    // before the recording starts.
    property Connections recordStart: Connections {
        target: ScreenRecorder
        function onStartRequested() {
            root.closePanels()
            recordDelay.restart()
        }
    }
    property Timer recordDelay: Timer {
        interval: 700
        onTriggered: ScreenRecorder.start()
    }

    // Kept on Style, where the pull-down's tile reads it too.
    function nightCheck() {
        const now = new Date()
        if (Style.nightSchedule === "custom") {
            const m = now.getHours() * 60 + now.getMinutes()
            const from = Style.nightFrom, to = Style.nightTo
            // A window that ends at or before it starts runs past midnight.
            Style.nightScheduled = from < to ? (m >= from && m < to) : (m >= from || m < to)
        } else if (Style.nightSchedule === "sun") {
            const t = Sun.times(now, Style.zoneLocation.x, Style.zoneLocation.y)
            Style.nightScheduled = t !== null && (now < t.rise || now >= t.set)
        } else {
            Style.nightScheduled = false
        }
    }
    // Dark theme on auto: dark from sunset to sunrise at the time zone's
    // city, as Night Light's schedule; 19:00 to 07:00 where the sun is not
    // known or does not set.
    function appearanceCheck() {
        if (Style.appearance !== "auto") return
        const now = new Date()
        const t = Sun.times(now, Style.zoneLocation.x, Style.zoneLocation.y)
        const h = now.getHours()
        Style.autoDark = t !== null ? (now < t.rise || now >= t.set) : (h < 7 || h >= 19)
    }
    property Timer nightTimer: Timer {
        interval: 60000
        repeat: true
        running: true
        triggeredOnStart: true
        onTriggered: {
            root.nightCheck()
            root.appearanceCheck()
        }
    }
    property Connections nightStyle: Connections {
        target: Style
        function onChanged() {
            root.nightCheck()
            root.appearanceCheck()
        }
    }
    // Night Light, Extra dim and colour inversion as one colour matrix the
    // compositor draws the screen through (ScreenColour). Night Light
    // follows a black body from 5500 K at the lowest setting to 2700 K at
    // the highest (Redshift's table), so whites warm and blue goes while
    // black stays black.
    readonly property bool nightOn: Style.nightOn
    readonly property var kelvinTable: [[2500, 1, 0.60, 0.27], [3000, 1, 0.72, 0.42], [3500, 1, 0.77, 0.56],
                                        [4500, 1, 0.86, 0.72], [5500, 1, 0.93, 0.87], [6500, 1, 1, 1]]
    function whitePoint(kelvin) {
        const t = kelvinTable
        if (kelvin <= t[0][0]) return t[0].slice(1)
        for (let i = 1; i < t.length; i++) {
            if (kelvin <= t[i][0]) {
                const f = (kelvin - t[i - 1][0]) / (t[i][0] - t[i - 1][0])
                return [1, 2, 3].map(c => t[i - 1][c] + (t[i][c] - t[i - 1][c]) * f)
            }
        }
        return [1, 1, 1]
    }
    // Display > Colours, as a Pixel's modes. The panel is a wide-gamut
    // (about DCI-P3) OLED shown unmanaged, which is the saturated Adaptive
    // look. Natural maps P3 onto sRGB, so colours are as content means
    // them; Boosted is Natural with saturation up a tenth, as on a Pixel.
    readonly property var p3ToSrgb: [[1.2249, -0.2247, 0], [-0.0420, 1.0419, 0], [-0.0197, -0.0786, 1.0979]]
    function saturation(s) {
        const l = [0.2126, 0.7152, 0.0722]
        return [0, 1, 2].map(i => [0, 1, 2].map(j => (1 - s) * l[j] + (i === j ? s : 0)))
    }
    function mul3(a, b) {
        return [0, 1, 2].map(i => [0, 1, 2].map(j => a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j]))
    }
    function modeMatrix() {
        if (Style.colourMode === "natural") return p3ToSrgb
        if (Style.colourMode === "boosted") return mul3(saturation(1.1), p3ToSrgb)
        return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    }
    // Colour correction, as Android's: each colour-vision deficiency's
    // simulation (Machado et al. 2009, full severity), with what it loses
    // shifted into the channels that are still seen (Fidaner et al.):
    // I + E(I - S).
    readonly property var cvdSim: ({
        protanomaly: [[0.152286, 1.052583, -0.204868], [0.114503, 0.786281, 0.099216], [-0.003882, -0.048116, 1.051998]],
        deuteranomaly: [[0.367322, 0.860646, -0.227968], [0.280085, 0.672501, 0.047413], [-0.011820, 0.042940, 0.968881]],
        tritanomaly: [[1.255528, -0.076749, -0.178779], [-0.078411, 0.930809, 0.147602], [0.004733, 0.691367, 0.303900]]
    })
    function correctionMatrix(mode) {
        if (mode === "greyscale") return saturation(0)
        const s = cvdSim[mode]
        if (!s) return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
        const e = mode === "tritanomaly" ? [[1, 0, 0.7], [0, 1, 0.7], [0, 0, 0]]
                                         : [[0, 0, 0], [0.7, 1, 0], [0.7, 0, 1]]
        const lost = [0, 1, 2].map(i => [0, 1, 2].map(j => (i === j ? 1 : 0) - s[i][j]))
        const shift = mul3(e, lost)
        return [0, 1, 2].map(i => [0, 1, 2].map(j => (i === j ? 1 : 0) + shift[i][j]))
    }
    function updateColour() {
        // Rows of [r, g, b, offset]; the colour mode first, then colour
        // correction, inversion, the warmth and dim.
        let m = modeMatrix()
        if (Style.colourCorrection !== "") m = mul3(correctionMatrix(Style.colourCorrection), m)
        m = m.map(row => row.concat(0))
        if (Style.invertColours) m = m.map(row => [-row[0], -row[1], -row[2], 1 - row[3]])
        if (nightOn) {
            const w = whitePoint(5500 - 2800 * Style.nightIntensity / 100)
            m = m.map((row, i) => row.map(v => v * w[i]))
        }
        if (Style.extraDim) m = m.map(row => row.map(v => v * 0.5))
        ScreenColour.set([].concat(m[0], m[1], m[2]))
    }
    onNightOnChanged: updateColour()
    property Connections colourStyle: Connections {
        target: Style
        function onChanged() { root.updateColour() }
    }

    property Window dimWindow: Window {
        id: dimWindow
        visible: Power.dimmed || root.dimTouched || root.tapWaking || dimShade.opacity > 0.01
        color: "transparent"
        title: "wild-shell dim"
        onVisibleChanged: if (visible) Compositor.setInputRegion(dimWindow, Qt.rect(0, 0, 0, 0))
        LayerShell.Window.scope: "wild-dim"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Rectangle {
            id: dimShade
            anchors.fill: parent
            color: "black"
            opacity: Power.dimmed && !System.hasBrightness ? 0.7 : 0
            Behavior on opacity { NumberAnimation { duration: Power.dimmed ? 400 : 150; easing.type: Easing.OutCubic } }
        }
        MouseArea {
            anchors.fill: parent
            enabled: Power.dimmed || root.dimTouched || root.tapWaking
            onPressed: root.dimTouched = true
            onReleased: root.dimTouched = false
            onCanceled: root.dimTouched = false
        }
    }

    // The fade to black as the screen goes off (250 ms, never a hard cut),
    // and up from black as it comes back (lock screen: effects.slow). It
    // stays black while the screen is off, so the first frame on waking is
    // black too; anything mapped meanwhile is put under it again.
    property Window fadeWindow: Window {
        id: fadeWindow
        visible: Power.fading || !Power.screenOn || fadeShade.opacity > 0.01
        color: "transparent"
        title: "wild-shell fade"
        onVisibleChanged: if (visible) Compositor.setInputRegion(fadeWindow, Qt.rect(-1, -1, 1, 1))
        LayerShell.Window.scope: "wild-fade"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Rectangle {
            id: fadeShade
            anchors.fill: parent
            color: "black"
            opacity: Power.fading || !Power.screenOn ? 1 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: Power.fading ? 250 : Motion.effectsSlowMs
                    easing.type: Power.fading ? Easing.InOutQuad : Motion.effectsEasing
                }
            }
        }
    }
    function fadeOnTop() {
        if (!fadeWindow.visible) return
        fadeWindow.visible = false
        fadeWindow.visible = Qt.binding(() => Power.fading || !Power.screenOn || fadeShade.opacity > 0.01)
    }

    // The end of the start-up animation, over the lock screen, once.
    property Window bootWindow: Window {
        id: bootWindow
        visible: false
        color: "transparent"
        title: "wild-shell start-up"
        LayerShell.Window.scope: "wild-boot"
        // Touches pass through to the lock screen underneath.
        onVisibleChanged: if (visible) Compositor.setInputRegion(bootWindow, Qt.rect(-1, -1, 1, 1))
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Loader {
            anchors.fill: parent
            active: bootWindow.visible
            sourceComponent: BootFinish {
                onFinished: bootWindow.visible = false
            }
        }
    }
    // The compositor holds the boot splash's last frame until this window
    // is on screen. With reduced motion there is nothing to play, so it goes
    // once it has been shown.
    property Connections bootShown: Connections {
        target: System
        function onFirstFrameShown() { if (Theme.reducedMotion) bootWindow.visible = false }
    }

    // Show the lock window whenever the phone locks, hide it once the unlock
    // animation has run.
    property Connections lockState: Connections {
        target: root
        function onLockedChanged() {
            if (root.locked) {
                lockScreen.reset()
                lockWindow.visible = true
                // Locked as the screen fades or once it is off: the lock
                // surface is new, so the black goes back over it.
                if (!Power.screenOn || Power.fading) Qt.callLater(root.fadeOnTop)
            }
        }
    }
    property Connections lockDone: Connections {
        target: lockScreen
        function onHidden() { lockWindow.visible = false }
    }

    // Hold power, press it twice, power and volume down (ButtonActions.qml).
    property ButtonActions buttons: ButtonActions {
        shell: root
        lockWindow: lockWindow
        homeWindow: homeWindow
        lockScreen: lockScreen
    }

    Component.onCompleted: {
        traceReady = true
        updateColour()
        // The short side: an app turned to landscape keeps the bars at
        // their portrait size.
        Theme.screenWidth = Qt.binding(() => {
            const w = Math.min(homeWindow.Screen.width, homeWindow.Screen.height)
            return w > 0 ? w : 390
        })
        homeWindow.visible = true
        lockWindow.visible = locked
        System.noteFirstFrame(bootWindow)
        bootWindow.visible = true
        System.setLocked(locked)
        ScreenSaver.locked = locked
        // The disk PIN typed at start counts as the PIN used.
        if (System.startUnlocked) Power.pinUsed()
        traceState()
    }
}
