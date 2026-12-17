import QtQuick
import QtQuick.Window

// Touch text selection, the same in every Wild OS app. Put one inside a
// TextInput or TextEdit (TextField, SearchField and SelectableText already
// have one):
//
//   TextInput { id: input; TextSelection { input: input } }
//
// Tap places the cursor. Double-tap selects the word. Long-press selects
// the word too (or, in an empty field, offers Paste), with a handle at each
// end that can be dragged, a magnifier over the finger while dragging, and
// a floating toolbar: Cut, Copy, Paste, Select all. Tapping elsewhere or
// Back puts it all away. Qt's own word selection, clipboard and cursor do
// the work; this adds the touch layer Qt lacks.
MouseArea {
    id: sel
    property Item input: parent
    readonly property bool editable: input && !input.readOnly
    readonly property bool secret: input && input.echoMode !== undefined && input.echoMode !== TextInput.Normal
    readonly property bool hasSelection: input && input.selectionStart !== input.selectionEnd
    property bool handlesShown: false
    property bool toolbarShown: false
    property int dragging: 0 // 1 start handle, 2 end handle

    anchors.fill: parent
    pressAndHoldInterval: 450
    cursorShape: Qt.IBeamCursor

    function positionAt(x, y) {
        return input.positionAt(x, y)
    }
    function hide(keepSelection) {
        handlesShown = false
        toolbarShown = false
        if (!keepSelection && input) input.deselect()
    }
    function selectWordAt(x, y) {
        input.forceActiveFocus()
        input.cursorPosition = positionAt(x, y)
        input.selectWord()
    }
    function showFor(how) {
        handlesShown = hasSelection && !secret
        toolbarShown = true
        Trace.log("selection " + how + " start=" + input.selectionStart + " end=" + input.selectionEnd
                  + " text=" + JSON.stringify(secret ? "" : input.selectedText))
    }

    // Double-tap is counted here rather than left to the platform, whose
    // double-click from touch is not dependable.
    property real lastTap: 0
    property point lastTapAt
    function doubleTap(m) {
        selectWordAt(m.x, m.y)
        showFor("double-tap")
        lastTap = 0
    }
    onClicked: (m) => {
        const now = Date.now()
        if (now - lastTap < 400 && Math.abs(m.x - lastTapAt.x) < Theme.u(24)
                && Math.abs(m.y - lastTapAt.y) < Theme.u(24)) {
            doubleTap(m)
            return
        }
        lastTap = now
        lastTapAt = Qt.point(m.x, m.y)
        hide(false)
        if (editable) {
            input.forceActiveFocus()
            input.cursorPosition = positionAt(m.x, m.y)
        }
    }
    onDoubleClicked: (m) => { if (lastTap !== 0) doubleTap(m) }
    onPressAndHold: (m) => {
        if (input.length === 0 && editable) {
            input.forceActiveFocus()
            toolbarShown = true
            Trace.log("selection long-press empty")
            return
        }
        selectWordAt(m.x, m.y)
        showFor("long-press")
    }

    Connections {
        target: sel.input
        function onActiveFocusChanged() { if (!sel.input.activeFocus && sel.editable) sel.hide(true) }
        function onTextChanged() { if (sel.dragging === 0) sel.hide(true) }
    }

    readonly property bool takesBack: handlesShown || toolbarShown
    onTakesBackChanged: takesBack ? BackHandlers.add(sel, () => { Trace.log("back selection"); sel.hide(false) })
                                  : BackHandlers.remove(sel)
    Component.onDestruction: BackHandlers.remove(sel)

    // Handles, magnifier and toolbar live on the window so a clipped field
    // cannot cut them off; their places are worked out every frame while
    // shown, as the page can scroll under them.
    Item {
        id: overlay
        parent: sel.Window.window ? sel.Window.window.contentItem : sel
        anchors.fill: parent
        z: 1000
        visible: sel.handlesShown || sel.toolbarShown

        property rect startRect
        property rect endRect
        function relayout() {
            if (!sel.input) return
            const a = sel.input.positionToRectangle(sel.input.selectionStart)
            const b = sel.input.positionToRectangle(sel.input.selectionEnd)
            const pa = sel.input.mapToItem(overlay, a.x, a.y)
            const pb = sel.input.mapToItem(overlay, b.x, b.y)
            startRect = Qt.rect(pa.x, pa.y, a.width, a.height)
            endRect = Qt.rect(pb.x, pb.y, b.width, b.height)
        }
        FrameAnimation {
            running: overlay.visible
            onTriggered: overlay.relayout()
        }

        // Taps outside put the selection away, as on Android.
        MouseArea {
            anchors.fill: parent
            enabled: overlay.visible && sel.dragging === 0
            onPressed: (m) => {
                const p = mapToItem(sel, m.x, m.y)
                const inside = p.x >= 0 && p.y >= 0 && p.x <= sel.width && p.y <= sel.height
                // Inside the text the tap goes on to the text itself.
                if (!inside) sel.hide(false)
                m.accepted = !inside
            }
        }

        component Handle: Item {
            id: handle
            property int which: 1
            property rect anchorRect
            readonly property real knob: Theme.u(22)
            width: Theme.u(44)
            height: Theme.u(44)
            visible: sel.handlesShown
            x: (which === 1 ? anchorRect.x - knob : anchorRect.x) - (width - knob) / 2 + (which === 1 ? 0 : 0)
            y: anchorRect.y + anchorRect.height - Theme.u(2)

            // A drop: round, with the corner toward the text squared off.
            Rectangle {
                x: (handle.width - handle.knob) / 2
                width: handle.knob
                height: handle.knob
                radius: width / 2
                color: Theme.accentStrong
                Rectangle {
                    width: parent.width / 2
                    height: parent.height / 2
                    x: handle.which === 1 ? parent.width / 2 : 0
                    color: parent.color
                }
            }

            MouseArea {
                anchors.fill: parent
                preventStealing: true
                onPressed: { sel.dragging = handle.which; sel.toolbarShown = false }
                onPositionChanged: (m) => {
                    // Aim just above the drop, at the text line it points to.
                    const p = mapToItem(sel.input, m.x, m.y - handle.height / 2 - Theme.u(8))
                    let pos = sel.input.positionAt(p.x, p.y)
                    const s = sel.input.selectionStart, e = sel.input.selectionEnd
                    if (handle.which === 1) sel.input.select(Math.min(pos, e - 1), e)
                    else sel.input.select(s, Math.max(pos, s + 1))
                    const f = mapToItem(overlay, m.x, m.y)
                    magnifier.show(f.x, f.y, p.x, p.y)
                }
                onReleased: {
                    sel.dragging = 0
                    magnifier.visible = false
                    sel.toolbarShown = true
                    Trace.log("selection handle start=" + sel.input.selectionStart + " end=" + sel.input.selectionEnd)
                }
            }
        }

        Handle { which: 1; anchorRect: overlay.startRect }
        Handle { which: 2; anchorRect: overlay.endRect }

        // The magnifier: the text under the finger at 1.25 times, in a
        // rounded window above it.
        Rectangle {
            id: magnifier
            visible: false
            width: Theme.u(110)
            height: Theme.u(46)
            radius: Theme.u(Theme.radiusControl)
            color: Theme.surface2
            border.color: Theme.border
            border.width: 1
            clip: true
            property real cx: 0
            property real cy: 0
            function show(fx, fy, ix, iy) {
                x = Math.max(0, Math.min(overlay.width - width, fx - width / 2))
                y = Math.max(0, fy - Theme.u(110))
                cx = ix
                cy = iy
                visible = true
            }
            ShaderEffectSource {
                anchors.fill: parent
                anchors.margins: 1
                sourceItem: magnifier.visible ? sel.input : null
                live: true
                readonly property real zoom: 1.25
                sourceRect: Qt.rect(magnifier.cx - width / zoom / 2, magnifier.cy - height / zoom / 2,
                                    width / zoom, height / zoom)
            }
        }

        // Cut, Copy, Paste, Select all.
        Rectangle {
            id: toolbar
            visible: sel.toolbarShown
            height: Theme.u(44)
            width: actions.width
            radius: Theme.u(Theme.radiusControl)
            color: Theme.surface2
            border.color: Theme.border
            border.width: 1
            readonly property real topY: Math.min(overlay.startRect.y, overlay.endRect.y)
            readonly property real midX: sel.hasSelection ? (overlay.startRect.x + overlay.endRect.x) / 2
                                                         : sel.input ? sel.input.mapToItem(overlay, sel.input.cursorRectangle.x, 0).x : 0
            x: Math.max(Theme.u(8), Math.min(overlay.width - width - Theme.u(8), midX - width / 2))
            y: topY - height - Theme.u(12) > Theme.topInset ? topY - height - Theme.u(12)
                                                             : Math.max(overlay.startRect.y, overlay.endRect.y) + overlay.endRect.height + Theme.u(36)
            Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }

            component Action: Item {
                property string text
                signal triggered()
                width: label.implicitWidth + Theme.u(28)
                height: Theme.u(44)
                Label { id: label; anchors.centerIn: parent; text: parent.text; size: 15; weight: 600 }
                Pressable { anchors.fill: parent; onClicked: parent.triggered() }
            }

            Loader {
                id: voice
                active: false
                source: Qt.resolvedUrl("SpeakVoice.qml")
            }

            Row {
                id: actions
                Action {
                    visible: sel.editable && sel.hasSelection && !sel.secret
                    text: qsTr("Cut")
                    onTriggered: { sel.input.cut(); Trace.log("selection cut"); sel.hide(true) }
                }
                Action {
                    visible: sel.hasSelection && !sel.secret
                    text: qsTr("Copy")
                    onTriggered: { sel.input.copy(); Trace.log("selection copy"); sel.hide(false) }
                }
                // Settings > Accessibility > Select to speak: the selection
                // read aloud.
                Action {
                    visible: Theme.selectToSpeak && sel.hasSelection && !sel.secret
                    text: qsTr("Speak")
                    onTriggered: {
                        if (!voice.item) voice.active = true
                        if (voice.item) voice.item.say(sel.input.selectedText)
                        sel.hide(false)
                    }
                }
                Action {
                    visible: sel.editable && sel.input && sel.input.canPaste
                    text: qsTr("Paste")
                    onTriggered: { sel.input.paste(); Trace.log("selection paste"); sel.hide(true) }
                }
                Action {
                    visible: sel.input && sel.input.length > 0
                             && (sel.input.selectionEnd - sel.input.selectionStart) < sel.input.length
                    text: qsTr("Select all")
                    onTriggered: {
                        sel.input.forceActiveFocus()
                        sel.input.selectAll()
                        sel.showFor("select-all")
                    }
                }
            }
        }
    }
}
