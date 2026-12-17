import QtQuick
import WildShell
import WildShell.Backend
import Wild.Ui as WUi

// Power and volume down (no board; D68). The screen flashes white, the
// picture shrinks into the bottom left corner, and Share, Edit and Delete
// wait beside it for a few seconds. Swipe the picture away, or leave it,
// and it goes; the file is already in Pictures/Screenshots. Share opens
// Wild.Ui's share sheet (the Share board). While locked only Delete is
// offered: sharing and Photos wait for the owner.
Item {
    id: preview
    property bool locked: false
    property string path: ""
    property bool thumbShown: false
    property bool sharing: false
    property string note: ""
    readonly property bool needed: flash.opacity > 0 || flying.running || thumbShown
                                   || slide.running || sharing || share.visible || toast.opacity > 0
    signal edited(string path)

    // Only the picture and its buttons take touches; the share sheet takes
    // the whole screen.
    readonly property rect inputRect: sharing ? Qt.rect(0, 0, width, height)
                                    : thumbShown ? Qt.rect(0, thumb.y - Theme.u(8), actions.x + actions.width + Theme.u(8),
                                                           thumb.height + Theme.u(16))
                                    : Qt.rect(-1, -1, 1, 1)

    readonly property real thumbWidth: Theme.u(92)
    readonly property real thumbHeight: Math.round(thumbWidth * height / Math.max(1, width))
    readonly property real thumbX: Theme.u(16)
    readonly property real thumbY: height - Theme.u(24) - Theme.u(20) - thumbHeight

    function take() {
        if (Screenshot.busy) return
        Screenshot.take()
    }
    function dismiss() {
        thumb.x = -thumb.width - Theme.u(20)
        thumbShown = false
        hideTimer.stop()
    }
    function fileUrl(p) { return p === "" ? "" : "file://" + p.split("/").map(encodeURIComponent).join("/") }

    // The share sheet is Wild.Ui's: it follows the shell's theme, accent
    // and bold text as an app's would.
    Component.onCompleted: {
        WUi.Theme.screenWidth = Qt.binding(() => Theme.screenWidth)
        WUi.Theme.dark = Qt.binding(() => Theme.dark)
        WUi.Theme.accent = Qt.binding(() => Theme.accent)
        WUi.Theme.boldText = Qt.binding(() => Theme.boldText)
        WUi.Theme.fontUi = Qt.binding(() => Theme.fontUi)
    }

    Connections {
        target: Screenshot
        function onCaptured(ms) {
            // The old picture makes way for the new one.
            preview.thumbShown = false
            Haptics.lift()
            flashIn.restart()
        }
        function onTaken(path) {
            preview.path = path
            preview.sharing = false
            flying.restart()
            preview.thumbShown = true
            hideTimer.restart()
        }
        function onFailed(reason) { preview.showNote(reason) }
        function onFinished(message, ok) {
            if (ok) preview.sharing = false
            if (message.length > 0) preview.showNote(message)
            if (ok && !preview.sharing) preview.dismiss()
        }
    }

    function showNote(text) {
        note = text
        toast.opacity = 1
        noteTimer.restart()
    }

    Rectangle {
        id: flash
        anchors.fill: parent
        color: "#ffffff"
        opacity: 0
        SequentialAnimation {
            id: flashIn
            NumberAnimation { target: flash; property: "opacity"; to: 0.85; duration: Theme.ms(60) }
            NumberAnimation { target: flash; property: "opacity"; to: 0; duration: Theme.ms(340); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
    }

    // The screenshot itself, full screen to the corner on the shell curve.
    Rectangle {
        id: thumb
        width: preview.thumbWidth
        height: preview.thumbHeight
        // Off to the left until a screenshot arrives, and again once it goes.
        x: -width - Theme.u(20)
        y: preview.thumbY
        radius: Theme.radiusTile
        color: Theme.surface1
        visible: preview.thumbShown || slide.running
        opacity: preview.thumbShown ? 1 - Math.max(0, preview.thumbX - x) / (width * 1.5) : 0
        Behavior on opacity { enabled: !swipe.active; NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        Behavior on x {
            enabled: (!swipe.active && !flying.running) && !Motion.reduced
            SpringAnimation { id: slide; spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 }
        }
        transformOrigin: Item.TopLeft
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Screenshot")

        WUi.RoundedImage {
            anchors.fill: parent
            anchors.margins: Theme.u(3)
            radius: parent.radius - Theme.u(3)
            source: preview.fileUrl(preview.path)
            sourceSize: Qt.size(preview.width, preview.height)
            fillMode: Image.PreserveAspectCrop
        }

        TapHandler {
            enabled: !preview.locked
            onTapped: { hideTimer.restart(); preview.edit() }
            onPressedChanged: if (pressed) hideTimer.stop(); else hideTimer.restart()
        }
        // Sideways to dismiss, past a third of its width.
        DragHandler {
            id: swipe
            yAxis.enabled: false
            xAxis.maximum: preview.thumbX + Theme.u(12)
            property bool past: false
            onActiveChanged: {
                if (active) {
                    hideTimer.stop()
                    past = false
                    return
                }
                if (preview.thumbX - thumb.x > thumb.width / 3) {
                    thumb.x = -thumb.width - Theme.u(20)
                    preview.dismiss()
                } else {
                    thumb.x = preview.thumbX
                    hideTimer.restart()
                }
            }
            onTranslationChanged: {
                const beyond = preview.thumbX - thumb.x > thumb.width / 3
                if (beyond !== past) {
                    past = beyond
                    Haptics.threshold()
                }
            }
        }
    }

    ParallelAnimation {
        id: flying
        NumberAnimation { target: thumb; property: "scale"; from: preview.width / preview.thumbWidth; to: 1; duration: Theme.ms(520); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { target: thumb; property: "x"; from: 0; to: preview.thumbX; duration: Theme.ms(520); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        NumberAnimation { target: thumb; property: "y"; from: 0; to: preview.thumbY; duration: Theme.ms(520); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
    }

    Column {
        id: actions
        x: thumb.x + thumb.width + Theme.u(10)
        anchors.bottom: thumb.bottom
        spacing: Theme.u(8)
        opacity: preview.thumbShown && !flying.running ? thumb.opacity : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

        Repeater {
            model: preview.locked
                   ? [{ key: "delete", text: qsTr("Delete"), glyph: WUi.Icons.trash }]
                   : [{ key: "share", text: qsTr("Share"), glyph: "M12 3v12M7 8l5-5 5 5M5 13v6a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-6" },
                      { key: "edit", text: qsTr("Edit"), glyph: "M4 20h4L19 9a2.8 2.8 0 0 0-4-4L4 16v4zM13.5 6.5l4 4" },
                      { key: "delete", text: qsTr("Delete"), glyph: WUi.Icons.trash }]
            delegate: Rectangle {
                id: chip
                required property var modelData
                // One width for the three, so they line up as a column.
                width: Theme.u(108)
                height: Theme.u(44)
                radius: Theme.radiusControl
                color: chipTap.pressed ? Theme.surface3 : Theme.surface1
                Accessible.role: Accessible.Button
                Accessible.name: modelData.text
                Row {
                    id: chipRow
                    anchors.verticalCenter: parent.verticalCenter
                    x: Theme.u(14)
                    spacing: Theme.u(8)
                    Glyph {
                        anchors.verticalCenter: parent.verticalCenter
                        size: Theme.u(18)
                        path: chip.modelData.glyph
                        color: chip.modelData.key === "delete" ? Theme.textDestructive : Theme.textPrimary
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: chip.modelData.text
                        color: chip.modelData.key === "delete" ? Theme.textDestructive : Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(14)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                }
                MouseArea {
                    id: chipTap
                    anchors.fill: parent
                    onClicked: {
                        Haptics.tick()
                        const key = chip.modelData.key
                        if (key === "share") preview.openShare()
                        else if (key === "edit") preview.edit()
                        else preview.remove()
                    }
                }
            }
        }
    }

    function openShare() {
        hideTimer.stop()
        Screenshot.refreshTargets()
        sharing = true
    }
    function edit() {
        Screenshot.edit(path)
        edited(path)
        dismiss()
    }
    function remove() {
        if (Screenshot.remove(path)) showNote(qsTr("Screenshot deleted"))
        thumb.x = -thumb.width - Theme.u(20)
        dismiss()
    }

    Timer {
        id: hideTimer
        interval: 6000
        onTriggered: if (!preview.sharing) preview.dismiss()
    }

    WUi.ShareSheet {
        id: share
        anchors.fill: parent
        open: preview.sharing
        title: qsTr("Share screenshot")
        subtitle: qsTr("Screenshots carry no location")
        thumbnail: preview.fileUrl(preview.path)
        people: Screenshot.people
        apps: Screenshot.apps.map(a => ({ name: a.name, icon: Apps.icon(a.id) }))
        stripMetadata: true
        onClosed: { preview.sharing = false; preview.dismiss() }
        onStripToggled: (on) => preview.showNote(qsTr("Screenshots never carry location or camera details"))
        onPersonPicked: (i) => Screenshot.sendTo(Screenshot.people[i].number, preview.path)
        onAppPicked: (i) => Screenshot.openIn(Screenshot.apps[i].id, preview.path)
        onCopyPicked: Screenshot.copy(preview.path)
        onSaveToFilesPicked: Screenshot.saveToFiles(preview.path)
        onPrintPicked: Screenshot.print(preview.path)
    }

    Rectangle {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.u(24) - Theme.u(20) - height
        width: toastText.implicitWidth + Theme.u(32)
        height: Theme.u(44)
        radius: Theme.radiusControl
        color: Theme.surface1
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        Text {
            id: toastText
            anchors.centerIn: parent
            text: preview.note
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(14)
        }
    }
    Timer { id: noteTimer; interval: 2500; onTriggered: toast.opacity = 0 }
}
