import QtQuick
import QtQuick.Window
import Wild.Ui
import WildKeyboard
import WildKeyboard.Backend
import "Layouts.js" as Layouts

// The keyboard's layer-shell surface (set up in main.cpp). It is mapped
// while a text field wants input and unmapped otherwise, so apps get the
// whole screen back.
Window {
    id: window
    width: Screen.width > 0 ? Screen.width : 440
    height: Math.round(Layouts.panelHeight * width / 390)
    color: KeyColours.panel
    title: "wild-keyboard"
    visible: false

    property bool previewMode: false

    // Reserves the keys' room so apps end where the keys start (set up in
    // main.cpp). It draws nothing and takes no touches.
    property Window spacer: Window {
        width: window.width
        height: 1
        color: "transparent"
        title: "wild-keyboard space"
        visible: window.visible && !window.previewMode
    }
    readonly property bool wanted: Ime.active && Ime.available && !System.hiddenByRequest

    // The screen's short side: in landscape the keys stay their portrait
    // height and only get wider, as on Android. A preview on a PC has a
    // monitor for a screen, so it keeps its width.
    Binding {
        target: Theme
        property: "screenWidth"
        value: {
            const s = Math.min(window.Screen.width, window.Screen.height)
            return window.previewMode || s <= 0 ? window.width : s
        }
    }

    // Dark or light, the accent and the text size from Wallpaper and style,
    // followed live: the keyboard lives for the whole session.
    FollowStyle {}

    Keyboard {
        id: keyboard
        anchors.fill: parent
        preview: window.previewMode
    }

    // A field handing focus to the next one deactivates and reactivates the
    // input method within a frame or two; waiting a moment before hiding
    // keeps the keyboard (and the app's layout) from flickering.
    Timer {
        id: hideTimer
        interval: 120
        onTriggered: window.visible = false
    }

    onWantedChanged: {
        if (previewMode)
            return
        if (wanted) {
            hideTimer.stop()
            window.visible = true
        } else {
            hideTimer.restart()
        }
    }
    onVisibleChanged: {
        if (previewMode)
            return
        System.height = height
        System.visible = visible
    }
    // With WILD_KEYBOARD_TRACE, when each frame reaches the compositor,
    // measured from the touch that caused it.
    onFrameSwapped: if (Ime.traceLatency) Ime.trace("frame", Ime.lastEventTime)

    Connections {
        target: Ime
        // A field asking again (a new one, or the same one tapped) brings the
        // keyboard back after it was pulled down or a shell hid it.
        function onActivated(fresh) { System.hiddenByRequest = false }
    }

    function showPreview(items, text) {
        previewMode = true
        keyboard.preview = true
        keyboard.suggestion = { items: items, autocorrect: "", typed: "" }
        visible = true
    }
}
