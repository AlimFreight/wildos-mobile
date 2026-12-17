import QtQuick
import WildShell
import WildShell.Backend

// One notification in the shade as a condensed row (Controls board): the
// app icon, the title, the app and time, and a one-line preview, on a slab
// of a gapped stack (3 points apart, 4 corners, 16 at the stack's ends).
// A tap opens it in place: the whole text and its actions (Open, Reply for
// an app that takes replies, then the app's own). A collapsed group shows
// its newest notification on a stack ("Mail · 3 new") with the next card
// peeking below. Rises in with the design's m-rise (40pt, 600 ms).
//
// Gestures (docs/gestures.md, Notifications), all following the finger:
//   sideways      past 40 percent of the width (or flung) it goes, a stacked
//                 group with it; let go short of that but past 48pt and it
//                 rests aside, showing Snooze and Settings behind it
//   down          opens a group, or a long notification's whole text
//   up            closes them again
//   long press    the app's settings (Settings, App info)
// Haptics mark each point where letting go changes what happens.
Item {
    id: item
    required property int index
    required property int notificationId
    required property string appName
    required property string appIcon
    required property string summary
    required property string body
    required property string time
    required property string desktopEntry
    required property string group
    required property int groupSize
    required property int groupIndex
    required property bool canReply
    required property string replyPlaceholder
    required property bool groupExpanded
    required property bool hasDefaultAction
    required property var actions
    // Set by the shade; the model's groupExpanded is what the card follows,
    // so a drag can close what a tap opened.
    property bool expanded: false
    property int riseDelay: 0
    property bool shown: true
    signal open()
    signal expand()

    readonly property bool isGroup: groupSize > 1
    readonly property bool stacked: isGroup && !groupExpanded && groupIndex === 0
    readonly property bool hidden: groupIndex > 0 && !groupExpanded
    readonly property real gap: Theme.u(3)
    // Where it sits in the stack, for its corners.
    readonly property bool firstRow: index === 0
    readonly property bool lastRow: !ListView.view || index + (stacked ? groupSize - 1 : 0) >= ListView.view.count - 1
    readonly property string appKey: desktopEntry !== "" ? desktopEntry : appName

    // A single notification shown whole (dragged down).
    property bool textOpen: false
    readonly property bool canExpand: stacked || (!isGroup && !textOpen && bodyText.truncated)
    readonly property bool canCollapse: (isGroup && groupExpanded) || textOpen

    // Snooze choices showing in place of the content.
    property bool snoozing: false
    // Reply chosen: the reply field in place of the actions.
    property bool replying: false

    visible: !hidden
    height: hidden ? 0 : card.height + (stacked ? Theme.u(16) + pull.peek : 0) + gap
    Behavior on height {
        enabled: (Theme.moveMs > 0 && !vertical.active) && !Motion.reduced
        SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 }
    }

    opacity: 0
    transform: Translate { id: rise; y: Theme.u(40) }
    onShownChanged: {
        if (shown) {
            riseAnim.restart()
        } else {
            riseAnim.stop()
            item.opacity = 0
            rise.y = Theme.u(40)
            // Groups opened in the shade close again with it.
            if (groupExpanded) Notifications.setGroupExpanded(group, false)
            textOpen = false
            snoozing = false
            replying = false
            card.x = 0
        }
    }
    Component.onCompleted: if (shown) riseAnim.restart()

    SequentialAnimation {
        id: riseAnim
        PauseAnimation { duration: Theme.ms(item.riseDelay) }
        ParallelAnimation {
            NumberAnimation { target: item; property: "opacity"; to: 1; duration: Theme.ms(600); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
            NumberAnimation { target: rise; property: "y"; to: 0; duration: Theme.ms(600); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
        ScriptAction { script: item.trace() }
    }

    // Where each card landed, for tests/emu/notifications.py.
    property LoggingCategory log: LoggingCategory { name: "wild.shell.cards"; defaultLogLevel: LoggingCategory.Info }
    function trace() {
        const p = card.mapToItem(null, 0, 0)
        console.info(log, "card id=" + notificationId + " group=" + group + " index=" + groupIndex
                     + " stacked=" + stacked + " x=" + Math.round(p.x) + " y=" + Math.round(p.y)
                     + " w=" + Math.round(card.width) + " h=" + Math.round(card.height))
    }
    onHeightChanged: if (shown && opacity === 1) traceTimer.restart()
    Timer { id: traceTimer; interval: Theme.moveMs + 50; onTriggered: item.trace() }

    function dismiss() {
        if (item.stacked) Notifications.dismissGroup(item.group)
        else Notifications.dismiss(item.notificationId)
    }
    function openSettings() {
        Apps.openAppInfo(item.appKey)
        item.open()
    }
    function sendReply(text) {
        if (text.trim() === "") return
        Haptics.tick()
        Keyboard.hide()
        replying = false
        Notifications.reply(item.notificationId, text)
    }
    function snooze(minutes) {
        Haptics.lift()
        snoozing = false
        if (item.stacked) Notifications.snoozeGroup(item.group, minutes)
        else Notifications.snooze(item.notificationId, minutes)
    }

    // The vertical pull, damped so the card leans rather than slides.
    QtObject {
        id: pull
        property real dy: 0
        readonly property real lean: dy >= 0 ? Math.min(Theme.u(28), dy * 0.35) : Math.max(-Theme.u(20), dy * 0.3)
        // A stack's lower card drops away as it is pulled open.
        readonly property real peek: item.stacked && dy > 0 ? Math.min(Theme.u(36), dy * 0.5) : 0
        readonly property real trigger: Theme.u(56)
        property bool past: false
        Behavior on dy {
            enabled: !vertical.active
            NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
    }

    // The next notification of the group, peeking out under the stack.
    Rectangle {
        visible: item.stacked
        x: Theme.u(14)
        y: Theme.u(16) + pull.peek + pull.lean
        width: item.width - Theme.u(28)
        height: card.height
        radius: Theme.u(4)
        color: Theme.notePeek
    }

    // Behind the card: Snooze and Settings, on whichever side it uncovers.
    readonly property real revealWidth: Theme.u(128)
    readonly property real revealAt: Theme.u(48)
    Row {
        id: behind
        readonly property bool onLeft: card.x > 0
        visible: Math.abs(card.x) > 1 && !item.snoozing
        opacity: Math.min(1, Math.abs(card.x) / item.revealWidth)
        x: onLeft ? Theme.u(14) : item.width - width - Theme.u(14)
        y: pull.lean + (card.height - height) / 2
        spacing: Theme.u(12)
        layoutDirection: onLeft ? Qt.LeftToRight : Qt.RightToLeft

        Repeater {
            model: [
                { key: "snooze", name: qsTr("Snooze"), glyph: "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0-18zM12 7.5v4.5l3 2" },
                { key: "settings", name: qsTr("Settings"), glyph: "M4 6h9M17 6h3M4 12h3M11 12h9M4 18h11M19 18h1M15 4v4M9 10v4M17 16v4" }
            ].filter(a => a.key !== "snooze" || Style.allowSnooze)
            delegate: Rectangle {
                id: action
                required property var modelData
                width: Theme.u(46)
                height: width
                radius: Theme.cornerFor(width)
                color: actionTap.pressed ? Theme.surface3 : Theme.surface2
                border.color: Theme.border
                border.width: 1
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name
                Glyph {
                    anchors.centerIn: parent
                    size: Theme.u(20)
                    path: action.modelData.glyph
                    }
                TapHandler {
                    id: actionTap
                    onTapped: {
                        Haptics.tick()
                        if (action.modelData.key === "snooze") {
                            item.replying = false
                            item.snoozing = true
                            card.x = 0
                        } else {
                            card.x = 0
                            item.openSettings()
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: card
        width: item.width
        y: pull.lean
        height: (item.snoozing ? snoozeRow.height : content.height) + Theme.u(24)
        color: Theme.noteCard
        topLeftRadius: Theme.u(item.firstRow ? 16 : 4)
        topRightRadius: Theme.u(item.firstRow ? 16 : 4)
        bottomLeftRadius: Theme.u(item.lastRow ? 16 : 4)
        bottomRightRadius: Theme.u(item.lastRow ? 16 : 4)
        clip: true
        opacity: 1 - Math.max(0, Math.abs(x) - item.revealWidth) / (item.width * 0.8)

        Behavior on x {
            enabled: (!horizontal.active) && !Motion.reduced
            SpringAnimation { id: xAnim; spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 }
        }

        Column {
            id: content
            x: Theme.u(14)
            y: Theme.u(12)
            width: parent.width - Theme.u(28)
            spacing: Theme.u(10)
            opacity: item.snoozing ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }

            Row {
                id: head
                width: parent.width
                spacing: Theme.u(12)

                AppIcon {
                    size: Theme.u(34)
                    shadow: false
                    // The shell's own notices (a screen recording) name one of its icons.
                    source: item.appIcon.startsWith("qrc:/qt/qml/WildShell/assets/icons/") ? item.appIcon : Apps.icon(item.appKey)
                }

                Column {
                    width: parent.width - Theme.u(34) - Theme.u(12)
                    spacing: Theme.u(2)
                    // The title, then the app and time on the same line.
                    Item {
                        width: parent.width
                        height: title.implicitHeight
                        Text {
                            id: title
                            width: Math.min(implicitWidth, parent.width - meta.implicitWidth - Theme.u(6))
                            text: item.summary !== "" ? item.summary : item.appName
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(15)
                            font.weight: Theme.weight(Font.DemiBold)
                            elide: Text.ElideRight
                        }
                        Text {
                            id: meta
                            anchors.left: title.right
                            anchors.leftMargin: Theme.u(6)
                            anchors.baseline: title.baseline
                            text: item.appName + (item.stacked ? " · " + item.groupSize + " new" : "") + " · " + item.time
                            color: Theme.textMeta
                            font.family: Theme.fontUi
                            font.weight: Theme.weight(Font.Normal)
                            font.pixelSize: Theme.u(13)
                        }
                    }
                    Text {
                        id: bodyText
                        width: parent.width
                        visible: item.body !== ""
                        text: item.body
                        textFormat: Text.PlainText
                        color: Theme.dark ? Qt.rgba(1, 1, 1, item.textOpen ? 0.85 : 0.75) : Theme.ink(item.textOpen ? 0.86 : 0.78)
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(14)
                        lineHeight: Theme.u(20)
                        lineHeightMode: Text.FixedHeight
                        wrapMode: item.textOpen ? Text.Wrap : Text.NoWrap
                        maximumLineCount: item.textOpen ? 40 : 1
                        elide: Text.ElideRight
                    }
                }
            }

            // Opened: what can be done with it, lined up with the text.
            Flow {
                id: actionRow
                visible: item.textOpen && !item.stacked && !item.replying && actionModel.length > 0
                x: Theme.u(46)
                width: parent.width - x
                spacing: Theme.u(8)
                readonly property var actionModel: {
                    const out = []
                    if (item.hasDefaultAction) out.push({ key: "default", label: qsTr("Open") })
                    if (item.canReply) out.push({ key: "reply", label: qsTr("Reply") })
                    return out.concat(item.actions || [])
                }
                Repeater {
                    model: actionRow.actionModel
                    Rectangle {
                        required property var modelData
                        height: Theme.u(36)
                        width: actionLabel.implicitWidth + Theme.u(28)
                        radius: Theme.u(10)
                        color: actionTap.pressed ? Theme.tilePressed : Theme.tileOff
                        Text {
                            id: actionLabel
                            anchors.centerIn: parent
                            text: modelData.label
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(14)
                            font.weight: Theme.weight(Font.DemiBold)
                        }
                        TapHandler {
                            id: actionTap
                            onTapped: {
                                if (modelData.key === "default") {
                                    Notifications.activate(item.notificationId)
                                    item.open()
                                } else if (modelData.key === "reply") {
                                    Haptics.tick()
                                    item.replying = true
                                    replyInput.forceActiveFocus()
                                } else {
                                    Notifications.invoke(item.notificationId, modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            // Reply: the field and the accent send button, lined up with
            // the text. Goes back as the KDE inline reply the app asked for.
            Row {
                id: replyRow
                visible: item.textOpen && !item.stacked && item.replying
                x: Theme.u(46)
                width: parent.width - x
                spacing: Theme.u(8)
                Rectangle {
                    width: parent.width - Theme.u(36) - Theme.u(8)
                    height: Theme.u(36)
                    radius: Theme.u(10)
                    color: Theme.tileOff
                    TextInput {
                        id: replyInput
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: Theme.u(12)
                        anchors.rightMargin: Theme.u(12)
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(14)
                        clip: true
                        onAccepted: item.sendReply(text)
                        // Keep the field in view once the keyboard has pushed the list up.
                        onActiveFocusChanged: if (activeFocus) keepInView.restart()
                        Timer {
                            id: keepInView
                            interval: Theme.moveMs + 50
                            onTriggered: if (item.ListView.view) item.ListView.view.positionViewAtIndex(item.index, ListView.Contain)
                        }
                    }
                    Text {
                        anchors.fill: replyInput
                        verticalAlignment: Text.AlignVCenter
                        visible: replyInput.text === "" && replyInput.preeditText === ""
                        text: item.replyPlaceholder !== "" ? item.replyPlaceholder : qsTr("Reply")
                        color: Theme.textSecondary
                        font: replyInput.font
                        elide: Text.ElideRight
                    }
                    TapHandler { onTapped: replyInput.forceActiveFocus() }
                }
                Item {
                    width: Theme.u(36)
                    height: width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Send")
                    scale: sendTap.pressed ? 0.92 : 1
                    Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
                    AccentFill { anchors.fill: parent; radius: width / 2 }
                    Glyph {
                        anchors.centerIn: parent
                        path: Glyphs.arrow
                        size: Theme.u(18)
                        color: Theme.accentInk
                    }
                    TapHandler {
                        id: sendTap
                        onTapped: {
                            if (replyInput.text.trim() === "") replyInput.forceActiveFocus()
                            else item.sendReply(replyInput.text)
                        }
                    }
                }
            }
        }

        // Snooze: for how long, in place of the content (15 min, 1 hour,
        // 2 hours, docs/decisions.md Notifications).
        Column {
            id: snoozeRow
            x: Theme.u(14)
            y: Theme.u(12)
            width: parent.width - Theme.u(28)
            spacing: Theme.u(10)
            visible: opacity > 0
            opacity: item.snoozing ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.ms(200) } }

            Item {
                width: parent.width
                height: Theme.u(24)
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Snooze %1 for").arg(item.appName)
                    width: parent.width - Theme.u(44)
                    elide: Text.ElideRight
                    color: Theme.textSecondary
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(13)
                }
            }
            Row {
                spacing: Theme.u(8)
                Repeater {
                    model: [{ text: qsTr("15 min"), minutes: 15 }, { text: qsTr("1 hour"), minutes: 60 }, { text: qsTr("2 hours"), minutes: 120 }]
                    delegate: Rectangle {
                        id: choice
                        required property var modelData
                        width: choiceText.implicitWidth + Theme.u(28)
                        height: Theme.u(36)
                        radius: Theme.u(10)
                        color: choiceTap.pressed ? Theme.tilePressed : Theme.tileOff
                        Accessible.role: Accessible.Button
                        Accessible.name: choiceText.text
                        Text {
                            id: choiceText
                            anchors.centerIn: parent
                            text: choice.modelData.text
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(14)
                            font.weight: Theme.weight(Font.DemiBold)
                        }
                        TapHandler { id: choiceTap; onTapped: item.snooze(choice.modelData.minutes) }
                    }
                }
            }
        }

        // Not now: back to the notification.
        Item {
            visible: item.snoozing
            anchors.right: parent.right
            anchors.top: parent.top
            width: Theme.u(48)
            height: Theme.u(48)
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Cancel")
            Glyph {
                anchors.centerIn: parent
                size: Theme.u(18)
                path: Glyphs.close
                color: Theme.textSecondary
            }
            TapHandler { onTapped: item.snoozing = false }
        }

        TapHandler {
            longPressThreshold: Theme.holdMs / 1000
            enabled: !item.snoozing
            onTapped: (point) => {
                if (card.x !== 0) {
                    card.x = 0
                    return
                }
                // The action buttons and the reply field handle their own
                // taps. Measured from the header, which never hides: Reply
                // swaps the rows within this same tap, before the Column has
                // placed the new one.
                if ((actionRow.visible || replyRow.visible) && point.position.y > content.y + head.y + head.height) return
                if (item.stacked) {
                    Haptics.tick()
                    Notifications.setGroupExpanded(item.group, true)
                    item.expand()
                    return
                }
                // In place: the whole text and the actions, and back.
                Haptics.tick()
                item.textOpen = !item.textOpen
                if (!item.textOpen) item.replying = false
            }
            onLongPressed: {
                Haptics.lift()
                item.openSettings()
            }
        }

        // Which way the finger is going, decided in the first few points of
        // movement, before either drag below can start: sideways always
        // belongs to the card; up and down only when they would open or
        // close something, else the list or the pull-down has them.
        property string axis: ""
        PointHandler {
            id: direction
            onActiveChanged: if (!active) card.axis = ""
            onPointChanged: {
                if (!active || card.axis !== "") return
                const dx = point.position.x - point.pressPosition.x
                const dy = point.position.y - point.pressPosition.y
                if (Math.hypot(dx, dy) < Theme.u(4)) return
                card.axis = Math.abs(dx) > Math.abs(dy) ? "x" : dy > 0 ? "down" : "up"
            }
        }

        DragHandler {
            id: horizontal
            target: null
            enabled: !item.snoozing
            yAxis.enabled: false
            xAxis.enabled: card.axis === "x"
            property real startX: 0
            property bool pastReveal: false
            onActiveChanged: {
                if (active) {
                    startX = card.x
                    pastReveal = Math.abs(startX) >= item.revealAt
                    return
                }
                const x = card.x
                const vx = centroid.velocity.x
                const flung = Math.abs(vx) > Theme.u(900) && Math.sign(vx) === Math.sign(x)
                if (Math.abs(x) > item.width * 0.4 || flung) {
                    card.x = Math.sign(x || vx) * (item.width + Theme.u(24))
                    dismissTimer.restart()
                } else if (Math.abs(x) >= item.revealAt) {
                    card.x = Math.sign(x) * item.revealWidth
                } else {
                    card.x = 0
                }
            }
            onTranslationChanged: {
                card.x = startX + translation.x
                const reveal = Math.abs(card.x) >= item.revealAt
                if (reveal !== pastReveal) {
                    pastReveal = reveal
                    Haptics.tick()
                }
            }
        }

        DragHandler {
            id: vertical
            target: null
            enabled: !item.snoozing && card.x === 0
            xAxis.enabled: false
            yAxis.enabled: (card.axis === "down" && item.canExpand) || (card.axis === "up" && item.canCollapse)
            grabPermissions: PointerHandler.CanTakeOverFromAnything
            onActiveChanged: {
                if (active) {
                    pull.past = false
                    return
                }
                const dy = pull.dy
                pull.dy = 0
                if (dy >= pull.trigger && item.canExpand) {
                    if (item.stacked) {
                        Notifications.setGroupExpanded(item.group, true)
                        item.expand()
                    } else {
                        item.textOpen = true
                    }
                } else if (dy <= -pull.trigger && item.canCollapse) {
                    if (item.isGroup && item.groupExpanded) Notifications.setGroupExpanded(item.group, false)
                    item.textOpen = false
                    item.replying = false
                }
            }
            onTranslationChanged: {
                pull.dy = translation.y
                const past = Math.abs(translation.y) >= pull.trigger
                if (past !== pull.past) {
                    pull.past = past
                    Haptics.crossed(past)
                }
            }
        }
    }

    // The card flies off first; then it leaves the list.
    Timer {
        id: dismissTimer
        interval: Theme.ms(220)
        onTriggered: item.dismiss()
    }
}
