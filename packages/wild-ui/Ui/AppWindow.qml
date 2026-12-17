import QtQuick
import QtQuick.Window

// The top-level window for a Wild OS app: page background, the page stack,
// the left-edge back swipe and the insets for the shell's status bar and
// home bar. Set initialPage to the first page's Component.
//
// previewChrome draws the boards' status row and home indicator so a
// screenshot taken outside wild-shell lines up with the design. Leave it
// off on the phone.
Window {
    id: win
    property bool previewChrome: false
    property Component initialPage
    property alias stack: stack
    // From Settings (style.conf), followed live: a change made in Settings
    // shows in an open app at once, as it does in the shell.
    property bool reducedMotion: read.reducedMotion
    property real motionScale: read.motionScale
    property real textScale: read.textScale
    property real displayScale: read.displayScale
    property bool boldText: read.boldText
    // dark or light. auto is resolved by the shell, which writes what it
    // stands at now as appearanceNow at sunset and sunrise. An app can bind
    // its own (Settings, previewing a choice).
    property bool dark: read.dark
    StyleReader { id: read }

    width: 390
    height: 844
    visible: true
    color: Theme.bgPage

    function push(page, props, immediate) { return stack.push(page, props || {}, immediate === true) }
    function pop() { return stack.depth > 1 ? stack.pop() : null }

    // The screen's short side, as the shell does: turned to landscape an app
    // keeps its sizes, as on Android, instead of growing to the long side.
    // Not the window's own height either, which the keyboard shortens. A
    // preview on a PC has a monitor for a screen, so it keeps its width.
    Binding {
        target: Theme
        property: "screenWidth"
        value: {
            const s = Math.min(win.Screen.width, win.Screen.height)
            return win.previewChrome || s <= 0 ? win.width : s
        }
    }
    Binding { target: Theme; property: "displayScale"; value: win.displayScale }
    Binding { target: Theme; property: "boldText"; value: win.boldText }
    Binding { target: Theme; property: "showPasswords"; value: read.showPasswords }
    Binding { target: Theme; property: "selectToSpeak"; value: read.selectToSpeak }
    Binding { target: Theme; property: "captions"; value: read.captions }
    Binding { target: Theme; property: "captionScale"; value: read.captionScale }
    Binding { target: Theme; property: "dark"; value: win.dark }
    // An app that changes the accent itself (Settings) binds this instead.
    property string accent: read.accent
    Binding {
        target: Theme
        property: "accent"
        when: /^#[0-9a-fA-F]{6}$/.test(win.accent)
        value: win.accent
    }
    Binding { target: Theme; property: "reducedMotion"; value: win.reducedMotion }
    Binding { target: Theme; property: "motionScale"; value: win.motionScale }
    Binding { target: Theme; property: "textScale"; value: win.textScale }
    Binding { target: Theme; property: "fontUi"; value: read.font }
    // The shell's status bar lies over apps (D45), so pages keep its row clear
    // whether the shell draws it or the preview row does.
    Binding { target: Theme; property: "topInset"; value: Theme.u(Theme.statusBar) }
    Binding { target: Theme; property: "bottomInset"; value: win.previewChrome ? Theme.u(24) : 0 }

    PageStack {
        id: stack
        anchors.fill: parent
        initialItem: win.initialPage
        focus: true
    }

    // Back (Qt::Key_Back, which the compositor sends for the system back
    // gesture, and Esc on a keyboard): first whatever is open on top (a
    // sheet, a dialog, the text toolbar), then the page; on the first page
    // the app closes, as on Android.
    property bool closeOnRootBack: true
    signal rootBack()
    function back() {
        if (BackHandlers.handle()) {
            Trace.log("back handled")
            return
        }
        if (stack.depth > 1) {
            const page = stack.currentItem
            if (page && typeof page.back === "function") page.back()
            else stack.pop()
            Trace.log("back page depth=" + stack.depth)
            return
        }
        Trace.log("back root")
        rootBack()
        if (closeOnRootBack) win.close()
    }
    Shortcut {
        sequences: ["Back", "Esc"]
        context: Qt.WindowShortcut
        onActivated: win.back()
    }

    // Back is an edge swipe from the left, as well as the visible button.
    // Under wild-shell the compositor takes the swipe first and the app gets
    // the Back key; this one is for running outside it. A drag handler, not
    // a MouseArea: the MouseArea took every press along the edge, so a page
    // could not be scrolled by a finger that started there.
    Item {
        width: Theme.u(16)
        height: parent.height
        DragHandler {
            id: edge
            target: null
            yAxis.enabled: false
            enabled: stack.depth > 1 && !stack.busy
            // translation is back to 0 by the time the drag ends; keep it.
            property real dx: 0
            onTranslationChanged: if (active) dx = translation.x
            onActiveChanged: {
                if (active) dx = 0
                else if (dx > Theme.u(60)) win.back()
            }
        }
    }

    LayoutBounds {
        anchors.fill: parent
        z: 1000
        visible: read.layoutBounds
        root: stack
    }

    StatusBarPreview {
        visible: win.previewChrome
    }
    Rectangle {
        visible: win.previewChrome
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(8)
        width: Theme.u(140)
        height: Theme.u(5)
        radius: height / 2
        color: Theme.textPrimary
    }
}
