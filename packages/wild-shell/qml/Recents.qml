import QtQuick
import QtQuick.Shapes
import WildShell
import WildShell.Backend

// Recent apps ("Recent apps" board): 250pt cards that snap to the centre,
// side cards at 0.92 scale and 75 percent opacity. Flick a card up to close
// it; tap it or pull it down to switch to it; long-press for App info and
// Close. Older apps lie to the left, as on Android, the same way as the
// quick switch along the home bar (a swipe right goes back in time).
//
// On wild-compositor (D48) each card is the app's live window, placed,
// scaled, cropped and rounded by the compositor over this surface; tapping
// one grows that window back to full screen. On stock Phoc the cards show
// screenshots.
Item {
    id: recents
    property bool shown: false
    readonly property bool live: WindowControl.available
    onShownChanged: {
        menuApp = ""
        if (!shown) {
            releaseCards()
            return
        }
        poke()
        // What the cards are, and which of them are on their way out: an
        // open app was missing from here (2026-11-27) and the journal
        // could not say which.
        console.info(liveLog, "recents shows", Windows.appIds().join(" ") || "nothing",
                     closing.length > 0 ? "closing " + closing.map(c => c.appId).join(" ") : "")
        if (!live) Windows.refreshThumbnails()
        // Open on the app just left, with older ones to its left.
        cards.positionViewAtIndex(0, ListView.Center)
        cards.currentIndex = 0
    }
    signal open(string appId)
    signal closeRequested()
    signal appInfo(string appId)

    // Closing from here is the user's word, as on Android: an app still
    // open 2 s after being asked (a sandboxed app, one that keeps running
    // in the background) is ended (Apps.forceStop).
    property var closing: []
    function closeApp(index) {
        const id = Windows.appIds()[index]
        Windows.close(index)
        watchClose([id])
        settleCheck.restart()
        // Its card has flown off, but the window stays until the app has
        // quit (up to 2 s, longer for some). With nothing else left there
        // was only an empty screen to look at, so home now.
        if (Windows.appIds().every(a => isClosing(a))) closeRequested()
    }
    // Opened again before it went: it must show.
    function reopened(appId) {
        if (!isClosing(appId)) return
        closing = closing.filter(c => c.appId !== appId)
        if (live && !shown) {
            WindowControl.reset(appId)
            WindowControl.commit(null)
        }
    }
    function isClosing(appId) {
        return closing.some(c => c.appId === appId)
    }
    function closeAll() {
        const ids = Windows.appIds()
        Windows.closeAll()
        watchClose(ids)
    }
    function watchClose(ids) {
        const now = Date.now()
        closing = closing.concat(ids.filter(id => !!id).map(id => ({ appId: id, at: now })))
        closeCheck.start()
    }
    Timer {
        id: closeCheck
        interval: 500
        repeat: true
        onTriggered: {
            const now = Date.now()
            const keep = []
            for (const c of recents.closing) {
                if (!Windows.hasApp(c.appId)) continue
                if (now - c.at >= 2000 && !c.stopped) {
                    Apps.forceStop(c.appId)
                    c.stopped = true
                }
                // Kept hidden while it goes (releaseCards); one still there
                // long after is shown again rather than lost.
                if (now - c.at >= 6000) {
                    if (recents.live && !recents.shown) {
                        WindowControl.reset(c.appId)
                        WindowControl.commit(null)
                    } else if (recents.live) {
                        // Still open with Recents up: its card was placed
                        // with the window hidden, and placing it again
                        // never showed it, so the app looked gone.
                        WindowControl.setVisible(c.appId, true)
                        recents.poke()
                    }
                    continue
                }
                keep.push(c)
            }
            recents.closing = keep
            if (keep.length === 0) stop()
        }
    }

    // The card whose menu is open (long-press), or "".
    property string menuApp: ""
    property int menuIndex: -1

    // Live cards: every frame while anything moves, each card's window is
    // put where the card's body is. A few quiet frames and it stops.
    property int quietFrames: 0
    property var placed: ({})
    property string opening: ""
    property real grow: 0
    function poke() { quietFrames = 0 }

    // Where each card's window was last put, to check against the cards
    // once a close has settled: a window left behind its card is the
    // flicker seen when closing from here, read from the journal.
    property var placedRects: ({})
    LoggingCategory {
        id: liveLog
        name: "wild.shell.live"
        defaultLogLevel: LoggingCategory.Info
    }
    Timer {
        id: settleCheck
        interval: Theme.moveMs + 400
        onTriggered: {
            if (!recents.live || !recents.shown) return
            const items = cards.contentItem.children
            for (let i = 0; i < items.length; i++) {
                const card = items[i]
                if (!card || card.appId === undefined || !card.body || !recents.placedRects[card.appId]) continue
                const p = card.body.mapToItem(recents, 0, 0)
                const r = recents.placedRects[card.appId]
                if (Math.abs(p.x - r.x) > 2 || Math.abs(p.y - r.y) > 2)
                    console.warn(liveLog, "card window out of place:", card.appId,
                                 "dx", Math.round(r.x - p.x), "dy", Math.round(r.y - p.y))
            }
            console.info(liveLog, "cards settled after a close")
        }
    }
    onOpacityChanged: poke()
    onScaleChanged: poke()
    onGrowChanged: poke()
    onArriveChanged: poke()

    // The app just left comes in from where it was (full screen, or where a
    // swipe up and hold had it) and settles into its card, rather than
    // jumping there. placed() runs once the window is drawn over this panel.
    property string arriving: ""
    property rect arriveFrom: Qt.rect(0, 0, 0, 0)
    property real arriveRadius: 0
    property real arrive: 0
    property var arrivePlaced: null
    property int arriveFrames: 0
    function enter(appId, from, radius, placed) {
        if (!live || appId === "" || from.width <= 0) {
            if (placed) placed()
            Qt.callLater(() => { recents.snapIn = false })
            return
        }
        arriving = appId
        arriveFrom = from
        arriveRadius = radius
        arrivePlaced = placed || null
        arriveFrames = 0
        arrive = 1
        arriveAnim.restart()
        poke()
    }
    function arrivalDone() {
        const f = arrivePlaced
        arrivePlaced = null
        if (f) f()
    }
    NumberAnimation {
        id: arriveAnim
        target: recents
        property: "arrive"
        to: 0
        duration: Theme.gestureMs
        easing.type: Easing.Bezier
        easing.bezierCurve: Theme.curve
        onFinished: {
            recents.arriving = ""
            recents.snapIn = false
        }
    }

    FrameAnimation {
        running: recents.live && recents.shown && recents.quietFrames < 3
        onTriggered: {
            recents.quietFrames++
            recents.pushCards()
        }
    }
    Connections {
        target: cards
        function onContentXChanged() { recents.poke() }
        function onCountChanged() { recents.poke() }
    }

    function pushCards() {
        const win = recents.Window.window
        const seen = {}
        const rects = {}
        const items = cards.contentItem.children
        for (let i = 0; i < items.length; i++) {
            const card = items[i]
            if (!card || card.appId === undefined || !card.body) continue
            const id = card.appId
            seen[id] = true
            const g0 = WindowControl.geometry(id)
            const g = g0.width > 0 ? g0 : Qt.rect(0, 0, recents.width, recents.height - Theme.u(24))
            if (opening !== "" && id !== opening) {
                WindowControl.setVisible(id, false)
                continue
            }
            const p0 = card.body.mapToItem(recents, 0, 0)
            const p1 = card.body.mapToItem(recents, card.body.width, card.body.height)
            let x = p0.x, y = p0.y, w = p1.x - p0.x, h = p1.y - p0.y
            let radius = Theme.radiusCard * w / card.body.width
            let alpha = card.opacity * recents.opacity
            if (id === opening) {
                // Grows from the card to the whole screen.
                x += (g.x - x) * grow
                y += (g.y - y) * grow
                w += (g.width - w) * grow
                h += (g.height - h) * grow
                radius *= 1 - grow
                alpha = 1
            } else if (id === arriving) {
                const k = arrive
                x += (arriveFrom.x - x) * k
                y += (arriveFrom.y - y) * k
                w += (arriveFrom.width - w) * k
                h += (arriveFrom.height - h) * k
                radius += (arriveRadius - radius) * k
                // Solid from the start: the panel fading in must not fade
                // the window out and back in with it.
                alpha += (1 - alpha) * k
            }
            const s = w / g.width
            rects[id] = { x: x, y: y }
            WindowControl.setCrop(id, Qt.rect(0, 0, g.width, h / s))
            WindowControl.setWindow(id, x, y, s, radius, alpha)
            if (!placed[id]) {
                WindowControl.setVisible(id, true)
                WindowControl.placeAbove(id, win)
            }
            seen[id] = true
        }
        const next = {}
        for (const id in seen) next[id] = true
        for (const id in placed) {
            if (seen[id]) continue
            if (isClosing(id)) WindowControl.setVisible(id, false)
            else WindowControl.reset(id)
        }
        placed = next
        placedRects = rects
        WindowControl.commit(win)
        // A frame more than it needs: the commit lands with this panel's
        // next frame, and what placed() does (unmapping home) must not
        // land first.
        if (arrivePlaced && ++arriveFrames >= 2) arrivalDone()
    }
    function releaseCards() {
        arriveAnim.stop()
        arriving = ""
        arrive = 0
        arrivalDone()
        if (!live) return
        // A window being closed is hidden rather than put back full screen:
        // put back, it showed for a moment before it went (the flicker
        // after closing from here).
        for (const id in placed) {
            if (isClosing(id)) WindowControl.setVisible(id, false)
            else WindowControl.reset(id)
        }
        placed = ({})
        opening = ""
        grow = 0
        WindowControl.commit(null)
    }
    function openCard(appId) {
        if (!live) {
            open(appId)
            return
        }
        opening = appId
        growAnim.restart()
    }
    NumberAnimation {
        id: growAnim
        target: recents
        property: "grow"
        from: 0
        to: 1
        duration: Theme.moveMs
        easing.type: Easing.Bezier
        easing.bezierCurve: Theme.curve
        onFinished: recents.open(recents.opening)
    }

    visible: opacity > 0
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 1.06
    // Arriving from the swipe up, the backdrop is there at once, as on
    // Android: fading it in let home and its icons show through behind the
    // window flying into its card. Opened any other way it fades.
    property bool snapIn: false
    Behavior on opacity {
        enabled: !recents.snapIn
        NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
    }
    Behavior on scale {
        enabled: (!recents.snapIn) && !Motion.reduced
        SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 }
    }

    Wallpaper {
        anchors.fill: parent
        dimTop: 0
        dimBottom: 0
        brightness: 0.3
    }

    StatusBar {
        anchors.left: parent.left
        anchors.right: parent.right
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(108)
        text: Windows.count > 0 ? "Recent apps" : "No recent apps"
        color: Theme.wallText
        opacity: recents.menuApp === "" ? 0.85 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        font.family: Theme.fontUi
        font.pixelSize: Theme.u(15)
        font.weight: Theme.weight(Font.DemiBold)
    }

    ListView {
        id: cards
        anchors.left: parent.left
        anchors.right: parent.right
        y: Theme.u(150)
        height: Theme.u(520 + 36 + 10)
        orientation: ListView.Horizontal
        layoutDirection: Qt.RightToLeft
        spacing: Theme.u(20)
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: (width - Theme.u(250)) / 2
        preferredHighlightEnd: (width + Theme.u(250)) / 2
        model: Windows
        clip: false
        // When a card goes, the others glide into the gap and the centre
        // follows them, as on Android, rather than snapping across.
        highlightMoveDuration: Theme.moveMs
        highlightMoveVelocity: -1
        removeDisplaced: Transition {
            NumberAnimation { properties: "x"; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
        displaced: Transition {
            NumberAnimation { properties: "x"; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }

        // The list spans the screen's width and takes every press for its
        // flick, so the background's tap never saw one beside the cards,
        // or anywhere in the middle once the last app had closed. A tap on
        // a card is the card's own (its handler is exclusive).
        TapHandler {
            onTapped: recents.backgroundTapped()
        }

        delegate: Item {
            id: card
            required property int index
            required property string appId
            required property string title
            required property string thumbnail
            readonly property alias body: body
            width: Theme.u(250)
            height: cards.height
            // The others gliding into a closed card's gap move only their
            // own x, not the list's: without this the frame loop stopped
            // and their windows were left behind, then jumped (the flicker).
            onXChanged: recents.poke()

            readonly property real offset: Math.abs((x - cards.contentX) + width / 2 - cards.width / 2) / (width + cards.spacing)
            scale: 1 - 0.08 * Math.min(1, offset)
            // Pushed up, the card fades as it goes, gone by about half its
            // height, as Android's does.
            opacity: (1 - 0.25 * Math.min(1, offset)) * Math.max(0, Math.min(1, 1 + (body.y - header.height - Theme.u(10)) / Theme.u(260)))

            Row {
                id: header
                x: Theme.u(4)
                spacing: Theme.u(8)
                AppIcon {
                    size: Theme.u(26)
                    shadow: false
                    source: Apps.icon(card.appId)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Apps.name(card.appId)
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                    font.weight: Theme.weight(Font.DemiBold)
                }
            }


            Rectangle {
                id: body
                y: header.height + Theme.u(10)
                onYChanged: recents.poke()
                width: parent.width
                height: Theme.u(520)
                radius: Theme.radiusCard
                color: Theme.bgApp
                border.color: Theme.border
                border.width: 1

                // The window as it was last drawn, cut to the card's corners.
                Image {
                    id: shot
                    visible: false
                    source: recents.live ? "" : card.thumbnail
                    width: body.width
                    height: body.height
                    fillMode: Image.PreserveAspectCrop
                    verticalAlignment: Image.AlignTop
                    asynchronous: false
                    cache: false
                    readonly property real cover: implicitWidth > 0 ? body.width / implicitWidth : 1
                }
                Shape {
                    anchors.fill: parent
                    visible: shot.status === Image.Ready
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: Theme.border
                        strokeWidth: 1
                        fillItem: shot
                        // The texture comes at the picture's own size; scale it to
                        // the card's width, keeping its shape, from the top.
                        fillTransform: PlanarTransform.fromScale(shot.cover, shot.cover)
                        PathRectangle {
                            x: 0.5; y: 0.5
                            width: body.width - 1
                            height: body.height - 1
                            radius: Theme.radiusCard
                        }
                    }
                }

                Column {
                    visible: shot.status !== Image.Ready && !recents.live
                    anchors.centerIn: parent
                    spacing: Theme.u(14)
                    AppIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: Theme.u(72)
                        source: Apps.icon(card.appId)
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.u(200)
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: card.title
                        color: Theme.textSecondary
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(14)
                    }
                }

                DragHandler {
                    id: flick
                    xAxis.enabled: false
                    yAxis.maximum: Theme.u(160)
                    // A short swipe or a flick up closes the app, as on
                    // Android (G3): 72pt, or 350pt/s upwards at the release.
                    // Pulled down the same way it opens, as on Android.
                    property bool past: false
                    property real lastVy: 0
                    onTranslationChanged: {
                        if (!active) return
                        lastVy = centroid.velocity.y
                        past = translation.y < -Theme.u(72)
                    }
                    onActiveChanged: {
                        if (active) {
                            past = false
                            return
                        }
                        if (past || lastVy < -Theme.u(350)) {
                            flyOff.from = body.y
                            flyOff.restart()
                        } else if (translation.y > Theme.u(72) || lastVy > Theme.u(350)) {
                            recents.openCard(card.appId)
                        } else {
                            body.y = Qt.binding(() => header.height + Theme.u(10))
                        }
                    }
                }
                // Off the top at about the finger's speed, then closed.
                SequentialAnimation {
                    id: flyOff
                    property alias from: flyStep.from
                    NumberAnimation {
                        id: flyStep
                        target: body
                        property: "y"
                        to: -card.height
                        duration: Motion.none ? 0 : Math.max(120, Math.min(260, Math.abs(card.height / Math.min(-1, flick.lastVy)) * 1000))
                        easing.type: Easing.OutQuad
                    }
                    ScriptAction { script: recents.closeApp(card.index) }
                }
                Behavior on y {
                    enabled: (!flick.active && recents.shown) && !Motion.reduced
                    SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 }
                }
                // A card pulled down to open stays where it was let go
                // while its window grows from it; it is back in line,
                // without a move, by the next time recent apps opens.
                Connections {
                    target: recents
                    function onShownChanged() {
                        if (!recents.shown) body.y = Qt.binding(() => header.height + Theme.u(10))
                    }
                }

                TapHandler {
                    longPressThreshold: Theme.holdMs / 1000
                    // Exclusive, or the background's tap would also go home.
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: {
                        if (recents.menuApp !== "") recents.menuApp = ""
                        else recents.openCard(card.appId)
                    }
                    onLongPressed: {
                        cards.currentIndex = card.index
                        recents.menuIndex = card.index
                        recents.menuApp = card.appId
                        Haptics.lift()
                    }
                }
            }
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(700)
        layoutDirection: Qt.RightToLeft
        spacing: Theme.u(6)
        visible: Windows.count > 1
        Repeater {
            model: Windows.count
            Rectangle {
                required property int index
                width: index === cards.currentIndex ? Theme.u(18) : Theme.u(6)
                height: Theme.u(6)
                radius: Theme.u(3)
                color: index === cards.currentIndex ? Theme.wallText : Theme.wallSkeleton
            }
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(56)
        spacing: Theme.u(10)
        visible: Windows.count > 0
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Flick a card up to close it"
            color: Theme.wallTextSecondary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(13)
        }
        PillButton {
            onWall: true
            anchors.horizontalCenter: parent.horizontalCenter
            height: Theme.u(44)
            raised: true
            text: "Close all"
            onClicked: {
                recents.closeAll()
                recents.closeRequested()
            }
        }
    }

    // Tap the empty background to go home, or to put a card's menu away.
    function backgroundTapped() {
        if (recents.menuApp !== "") recents.menuApp = ""
        else recents.closeRequested()
    }
    TapHandler {
        onTapped: recents.backgroundTapped()
    }

    // The last app closed: nothing is left to show, so home, as on Android.
    // "Close all" goes home on its own.
    Connections {
        target: Windows
        function onCountChanged() {
            if (recents.shown && Windows.count === 0) recents.closeRequested()
        }
    }

    // A card's menu (LongPress board's menu, the app's own rows): over the
    // card's name, where no window is drawn.
    Rectangle {
        id: menu
        readonly property bool shown: recents.menuApp !== ""
        visible: opacity > 0
        opacity: shown ? 1 : 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.u(150 - 8) - height
        width: Theme.u(268)
        height: menuColumn.height + 2
        radius: Theme.radiusControl
        color: Theme.card
        clip: true
        scale: shown ? 1 : 0.92
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        // Keeps a tap on the menu from reaching the background behind it.
        MouseArea { anchors.fill: parent }
        Column {
            id: menuColumn
            x: 1
            y: 1
            width: parent.width - 2
            MenuRow {
                width: parent.width
                text: "App info"
                glyph: "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0 -18zM12 11v6M12 7.5v.5"
                onClicked: {
                    const id = recents.menuApp
                    recents.menuApp = ""
                    recents.appInfo(id)
                }
            }
            MenuRow {
                width: parent.width
                divider: true
                danger: true
                text: "Close"
                glyph: "M6 6l12 12M18 6L6 18"
                onClicked: {
                    const i = recents.menuIndex
                    recents.menuApp = ""
                    if (i >= 0 && i < Windows.count) recents.closeApp(i)
                }
            }
        }
    }
}
