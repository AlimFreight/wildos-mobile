import QtQuick
import QtQuick.Window
import org.kde.layershell 1.0 as LayerShell
import WildShell
import WildShell.Backend

// What the hardware buttons do beyond screen on and off (docs/gestures.md,
// Buttons): hold power for the power menu, press it twice for the camera,
// power and volume down for a screenshot. Power (power.cpp) reads the keys;
// this puts the result on screen.
//
// An app over the lock screen: the camera that a double press opens while
// locked (wild-camera --secure), and the emergency dialer. The lock screen
// and home are unmapped while that app's window is in front, and come
// back the moment it closes, loses the front, or the screen goes off. The
// phone stays locked throughout: the status bar, home bar and panels stay
// unmapped as for any locked phone, and a bar of its own at the bottom
// returns to the lock screen.
QtObject {
    id: buttons

    property var shell
    property Window lockWindow
    property Window homeWindow
    property Item lockScreen

    readonly property string secureCameraId: "org.wildos.Camera.Secure"
    readonly property string phoneId: "org.wildos.Phone"
    // Clock's ringing screen goes over the lock screen too, titled "Alarm",
    // and lights the screen for it.
    readonly property string clockId: "org.wildos.Clock"

    // What the buttons did, for tests/emu/buttons.py: rare, so always on.
    property LoggingCategory log: LoggingCategory { name: "wild.shell.buttons"; defaultLogLevel: LoggingCategory.Info }

    // The app allowed over the lock screen, while it starts and runs.
    property string overLockApp: ""
    property bool overLockShown: false

    function startOverLock(appId) {
        overLockApp = appId
        overLockShown = false
        overLockGiveUp.restart()
        if (Windows.hasApp(appId)) showOverLock()
    }
    function showOverLock() {
        overLockGiveUp.stop()
        // The window must be in front before the lock goes: hiding the lock
        // over an app left behind home showed nothing at all (QA Q1).
        Windows.activateApp(overLockApp)
        overLockShown = true
        lockWindow.visible = false
        homeWindow.visible = false
        console.info(log, "over-lock app=" + overLockApp)
    }
    function endOverLock() {
        if (overLockApp === "" && !overLockShown) return
        const was = overLockShown
        const app = overLockApp
        overLockApp = ""
        overLockShown = false
        overLockGiveUp.stop()
        if (app === phoneId) emergencyFromLock = false
        if (!was) return
        if (shell.locked) {
            lockScreen.reset()
            lockWindow.visible = true
            if (!Power.screenOn) Qt.callLater(shell.fadeOnTop)
        }
        homeWindow.visible = shell.homeShown || shell.gestureHome
        // The camera quits itself on leaving the front; this makes sure.
        if (app === secureCameraId) closeSecureCamera()
        console.info(log, "over-lock app=none")
    }
    // A cold start of the camera can take seconds on a busy phone.
    property Timer overLockGiveUp: Timer { interval: 20000; onTriggered: buttons.overLockApp = "" }

    // The camera that ran over the lock screen never outlives it.
    function closeSecureCamera() {
        for (let i = windowList.count - 1; i >= 0; --i) {
            const w = windowList.objectAt(i)
            if (w && w.appId === secureCameraId) Windows.close(i)
        }
    }

    property Connections overLockWindows: Connections {
        target: Windows
        function onAppMapped(appId) {
            // Phone and Clock go by their window titles (checkPhone below).
            if (appId === buttons.phoneId || appId === buttons.clockId) return
            if (buttons.overLockApp !== "" && appId === buttons.overLockApp && buttons.shell.locked) buttons.showOverLock()
            // Too late (it took longer to start than the lock waits), or the
            // phone was unlocked meanwhile: it never shows.
            else if (appId === buttons.secureCameraId) buttons.closeSecureCamera()
        }
        function onActiveChanged() {
            // Phoc hands focus to the lock or a shell surface for a moment
            // as surfaces come and go; only another app taking the front
            // ends it.
            const id = Windows.activeAppId
            if (buttons.overLockShown && id !== "" && id !== buttons.overLockApp) buttons.endOverLock()
        }
        function onCountChanged() {
            if (buttons.overLockShown && !Windows.hasApp(buttons.overLockApp)) buttons.endOverLock()
        }
    }
    property Connections overLockPower: Connections {
        target: Power
        function onScreenOnChanged() {
            if (!Power.screenOn) buttons.endOverLock()
            else buttons.checkPhone()
        }
    }
    property Connections overLockUnlock: Connections {
        target: buttons.shell
        function onLockedChanged() {
            if (buttons.shell.locked) return
            buttons.endOverLock()
            buttons.closeSecureCamera()
        }
    }

    // Phone over the lock screen: only its call window (an incoming call, a
    // call under way, the emergency dialer), which wild-phone marks by its
    // title. The moment the title says anything else (the call ended and
    // the dialer is back), the lock screen returns; the rest of Phone needs
    // an unlock. The emergency dialer counts only when it was opened from
    // the lock: one left open behind an unlocked phone stays behind the
    // lock, as on Android.
    readonly property var phoneLockTitles: ["Call", "Emergency call"]
    property bool emergencyFromLock: false
    property string phoneTitle: ""
    property Instantiator windowList: Instantiator {
        model: Windows
        delegate: QtObject {
            required property string appId
            required property string title
            onTitleChanged: buttons.phoneTitlesChanged()
            Component.onCompleted: buttons.phoneTitlesChanged()
            Component.onDestruction: buttons.phoneTitlesChanged()
        }
    }
    function phoneTitlesChanged() { Qt.callLater(checkPhone) }
    function checkPhone() {
        let title = ""
        let app = ""
        for (let i = 0; i < windowList.count; ++i) {
            const w = windowList.objectAt(i)
            // Qt puts the app's display name after the title, joined by a
            // spaced em dash (U+2014).
            const base = w ? w.title.split(" " + String.fromCharCode(0x2014) + " ")[0] : ""
            if (w && w.appId === phoneId && phoneLockTitles.indexOf(base) >= 0
                    && (base !== "Emergency call" || emergencyFromLock)) {
                title = base
                app = phoneId
            } else if (w && w.appId === clockId && base === "Alarm") {
                title = base
                app = clockId
            }
        }
        phoneTitle = title
        // An alarm lights the screen itself; a call's ring already has.
        if (app === clockId && shell.locked && !Power.screenOn) Power.turnScreenOn()
        if (title !== "" && shell.locked && Power.screenOn && !overLockShown) {
            overLockApp = app
            showOverLock()
            console.info(log, "over-lock title=" + title)
        } else if (title === "" && overLockShown && (overLockApp === phoneId || overLockApp === clockId)) {
            endOverLock()
        }
    }

    function openCamera() {
        Haptics.lift()
        powerMenu.close()
        if (shell.locked) {
            startOverLock(secureCameraId)
            Power.openCamera(true)
        } else {
            shell.openApp(Power.defaultCameraApp(), Qt.point(homeWindow.width / 2, homeWindow.height / 2))
        }
    }

    function openEmergency() {
        if (shell.locked) emergencyFromLock = true
        else shell.expectApp(phoneId)
        Power.openEmergency()
    }

    // For the accessibility menu: the same as the buttons do.
    function openPowerMenu() {
        Haptics.lift()
        powerMenu.open()
    }
    function takeScreenshot() { screenshot.take() }

    property Connections keys: Connections {
        target: Power
        function onPowerMenuRequested() {
            Haptics.lift()
            powerMenu.open()
        }
        function onCameraRequested() { buttons.openCamera() }
        function onScreenshotRequested() { screenshot.take() }
    }

    property Window powerMenuWindow: Window {
        id: powerMenuWindow
        visible: powerMenu.needed
        color: "transparent"
        title: "wild-shell power menu"
        LayerShell.Window.scope: "wild-power-menu"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive

        PowerMenu {
            id: powerMenu
            anchors.fill: parent
            locked: buttons.shell.locked
            lockScreen: buttons.lockScreen
            onEmergency: buttons.openEmergency()
            onLockdown: {
                buttons.lockScreen.lockdown = true
                buttons.shell.lock()
            }
            onShownChanged: console.info(buttons.log, "power-menu=" + shown)
        }
    }

    property Window screenshotWindow: Window {
        id: screenshotWindow
        visible: screenshot.needed
        color: "transparent"
        title: "wild-shell screenshot"
        LayerShell.Window.scope: "wild-screenshot"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                                   | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: screenshot.sharing ? LayerShell.Window.KeyboardInteractivityOnDemand
                                                                    : LayerShell.Window.KeyboardInteractivityNone
        onVisibleChanged: if (visible) Compositor.setInputRegion(screenshotWindow, screenshot.inputRect)

        ScreenshotPreview {
            id: screenshot
            anchors.fill: parent
            locked: buttons.shell.locked
            onInputRectChanged: Compositor.setInputRegion(screenshotWindow, inputRect)
            onEdited: (path) => {
                if (!buttons.shell.locked) buttons.shell.expectApp("org.wildos.Photos")
            }
        }
    }

    // Over the lock screen: the way back to it.
    property Window overLockBarWindow: Window {
        id: overLockBarWindow
        visible: buttons.overLockShown
        color: "transparent"
        title: "wild-shell over-lock bar"
        height: Theme.u(28)
        LayerShell.Window.scope: "wild-overlock-bar"
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft
                                   | LayerShell.Window.AnchorRight
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(8)
            width: Theme.u(134)
            height: Theme.u(5)
            radius: height / 2
            color: "#ffffff"
            opacity: 0.9
        }
        // Up from the bottom edge, or a tap on the bar: back to the lock.
        MouseArea {
            anchors.fill: parent
            onReleased: buttons.endOverLock()
        }
    }
}
