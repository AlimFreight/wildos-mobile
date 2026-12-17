import QtQuick
import Wild.Ui
import WildPhone.Backend

// Phone: the dialer, with the call screen sliding up over it during a call.
AppWindow {
    id: win
    // "Call" and "Emergency call" are not translated: wild-shell lets only a
    // Phone window with one of these titles show over the lock screen.
    title: Calls.inCall ? "Call" : Launcher.emergency ? "Emergency call"
         : Platform.demo ? qsTr("Phone (demo)") : qsTr("Phone")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    // Started by the session for incoming calls: no window until needed.
    visible: !Launcher.daemon || (Calls.inCall && !Calls.silenced) || Launcher.emergency
    initialPage: Component {
        DialerPage {
            emergency: Launcher.emergency
            info: Launcher.emergency ? Launcher.emergencyInfo() : ({})
            number: Launcher.emergency ? "112" : Launcher.initialNumber
            onCancelled: win.endEmergency()
        }
    }

    function bringUp() {
        win.visible = true
        win.raise()
        win.requestActivate()
    }

    // Leaving the emergency dialer leaves nothing of the phone behind: over
    // the lock screen that is what keeps the lock whole.
    function endEmergency() {
        if (!Launcher.emergency) return
        Launcher.emergency = false
        if (win.stack.currentItem) win.stack.currentItem.number = ""
        if (Launcher.daemon) win.visible = false
        else Qt.quit()
    }
    onRootBack: endEmergency()

    Connections {
        target: Launcher
        function onShowRequested(number) {
            if (number.length > 0 && win.stack.currentItem) win.stack.currentItem.number = number
            win.bringUp()
        }
        function onEmergencyChanged() {
            if (!Launcher.emergency) return
            if (win.stack.currentItem) win.stack.currentItem.number = "112"
            win.bringUp()
        }
    }
    // A window that came up for a call goes again when the call is over, so
    // the dialer is never left out (over the lock screen least of all).
    property bool shownForCall: false
    Connections {
        target: Calls
        function onShowRequested() {
            if (!win.visible && Calls.inCall) win.shownForCall = true
            win.bringUp()
        }
        function onChanged() {
            if (Calls.inCall || !win.shownForCall) return
            win.shownForCall = false
            if (Launcher.daemon && !Launcher.emergency) win.visible = false
        }
    }

    CallScreen {
        anchors.fill: parent
    }

    // Emergency SOS, over the emergency dialer until the call is placed.
    SosCountdown {
        id: sos
        anchors.fill: parent
        onCancelled: {
            Launcher.sos = false
            win.endEmergency()
        }
    }
    Component.onCompleted: if (Launcher.sos) sos.start()
    Connections {
        target: Launcher
        function onEmergencyChanged() { if (Launcher.sos && !sos.active) sos.start() }
    }
}
