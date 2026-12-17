import QtQuick
import WildShell
import WildShell.Backend

// The one pull-down (D58), on the v3 "Controls" (first pull) and "Shade"
// (expanded) boards. Pull down anywhere along the top edge and it comes
// down under the finger: the controls card (ControlsCard) with the
// notifications below (Shade). Pull down again on it and the card opens,
// under the finger, into every tile in rows, while the notifications slide
// down and fold into the "N Notifications" button. Swiping up folds the
// card back first; the next swipe takes the pull-down away. Every move
// follows the finger; a release settles by where it is and how fast it was
// going, on the shell curve.
Item {
    id: pull
    property var shell
    // How far the top edge pull has brought it down (0 to 1); 1 once open.
    property real open: 0
    // The top edge pull is under way (TopEdge): follow it exactly.
    property bool pulling: false
    signal closeRequested()
    signal editRequested()

    // 0 folded, 1 opened out, anything in between while the finger is on it.
    readonly property real expand: expandSpring.value
    // How far a swipe up has taken an open pull-down away (0 to 1).
    readonly property real lift: liftSpring.value
    property bool dragging: false

    // Polish doc P1, M2, M3: the finger moves these directly; let go, they
    // spring on at its speed, and a new pull catches them where they are.
    Spring { id: expandSpring; token: Motion.panel; precision: 0.001; to: 0 }
    Spring { id: liftSpring; token: Motion.panel; precision: 0.001; to: 0 }
    Spring { id: drop; token: Motion.panel; to: 0 }
    readonly property real dropTarget: height * reveal
    onDropTargetChanged: {
        if (pulling || dragging) drop.follow(dropTarget)
        // The lift springs on its own; the sheet goes with it.
        else if (liftSpring.moving) drop.jump(dropTarget)
        else drop.release(dropTarget)
    }

    readonly property real reveal: open * (1 - lift)
    // How much of it is on screen now, animation included.
    readonly property real shownFraction: sheet.height / Math.max(1, height)
    readonly property bool settled: open >= 1 && lift === 0 && !dragging

    visible: sheet.height > 0
    // Ready for the next pull once it has gone.
    onVisibleChanged: if (!visible) {
        expandSpring.jump(0)
        liftSpring.jump(0)
    }

    // Settled states come from the shell too (a banner opens the
    // notifications, closing panels folds it).
    Connections {
        target: pull.shell
        function onPanelChanged() {
            if (pull.dragging) return
            if (pull.shell.panel === "controls") expandSpring.release(1)
            else if (pull.shell.panel === "shade") expandSpring.release(0)
        }
    }

    function openSettings() {
        // The same launch as the Settings icon: the card grows from the cog
        // and the pull-down goes with it.
        for (const id of ["org.wildos.Settings", "org.gnome.Settings", "gnome-control-center"]) {
            if (Apps.installed(id)) {
                pull.shell.openApp(id, cog.mapToItem(pull, cog.width / 2, cog.height / 2))
                return
            }
        }
        pull.closeRequested()
    }

    // A tile held down: Settings opens straight at that tile's page. Not
    // running yet, it takes a moment to start, so the launch card grows from
    // the tile meanwhile, as from its icon; running, its window comes
    // forward on that page by itself.
    function openSettingsPage(page, origin) {
        const id = "org.wildos.Settings"
        if (Apps.installed(id) && pull.shell.windowOf(id) === "") {
            pull.shell.openApp(id, origin, () => Apps.openSettingsPage(page))
            return
        }
        if (Apps.installed(id)) Apps.openSettingsPage(page)
        pull.closeRequested()
    }

    // A 44pt square button, radius 12, in the tiles' translucent tone.
    component HeaderButton: Rectangle {
        id: hb
        property string glyph
        // Or a whole SVG drawing, for marks that are not line glyphs.
        property string svg
        property real glyphSize: Theme.u(20)
        signal clicked()
        width: Theme.u(44)
        height: width
        radius: Theme.u(12)
        color: Theme.panelTile
        scale: hbTap.pressed ? 0.92 : 1
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        Glyph {
            visible: hb.svg === ""
            anchors.centerIn: parent
            size: hb.glyphSize
            path: hb.glyph
        }
        Image {
            visible: hb.svg !== ""
            anchors.centerIn: parent
            width: hb.glyphSize
            height: width
            sourceSize: Qt.size(width * 2, height * 2)
            source: hb.svg !== "" ? "data:image/svg+xml;base64," + Qt.btoa(hb.svg) : ""
        }
        TapHandler {
            id: hbTap
            onTapped: hb.clicked()
        }
    }

    // Shown top down: the sheet's bottom edge is where the finger is.
    Item {
        id: sheet
        width: parent.width
        height: Math.max(0, Math.min(parent.height, drop.value))
        clip: true

        Item {
            id: body
            width: pull.width
            height: pull.height
            // A little travel of its own as it comes, so it slides in
            // rather than being uncovered.
            y: -(1 - sheet.height / Math.max(1, pull.height)) * Theme.u(48)

            Rectangle { anchors.fill: parent; color: Theme.panelGround }
            Wallpaper {
                anchors.fill: parent
                dimTop: 0
                dimBottom: 0
                brightness: Theme.panelWallBrightness
                opacity: Theme.panelWallOpacity
            }

            StatusBar {
                anchors.left: parent.left
                anchors.right: parent.right
                ink: Theme.textPrimary
            }

            // Time 30pt light with the date beside it; Edit controls and
            // Settings, 14pt under the status line. Opened out, Settings goes.
            Item {
                id: header
                x: Theme.u(22)
                y: Theme.u(34 + 14)
                width: parent.width - Theme.u(22 + 16)
                height: Theme.u(44)
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(10)
                    Text {
                        id: time
                        text: Clock.time
                        color: Theme.textPrimary
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(28)
                        font.weight: Theme.weight(Font.Light)
                        font.letterSpacing: -0.03 * Theme.u(30)
                        lineHeight: Theme.u(36)
                        lineHeightMode: Text.FixedHeight
                    }
                    Text {
                        anchors.baseline: time.baseline
                        text: Clock.date
                        color: Theme.textSecondary
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(15)
                    }
                }
                HeaderButton {
                    id: cog
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: 1 - pull.expand
                    // Over the lock screen: the tiles only, nothing that
                    // opens Settings or shows what is on the phone.
                    visible: opacity > 0 && !pull.shell.locked
                    glyphSize: Theme.u(22)
                    // The v3 cog (Controls board): eight teeth round a disc.
                    svg: '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64"><g fill="' + Theme.textPrimary + '">'
                         + '<rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(0 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(45 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(90 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(135 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(180 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(225 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(270 32 32)"/><rect x="28.5" y="10" width="7" height="10" rx="2" transform="rotate(315 32 32)"/>'
                         + '<circle cx="32" cy="32" r="15"/></g><circle cx="32" cy="32" r="6.5" fill="' + (Theme.dark ? "#1d1f21" : "#ffffff") + '"/></svg>'
                    onClicked: pull.openSettings()
                }
                HeaderButton {
                    anchors.right: parent.right
                    anchors.rightMargin: (Theme.u(44) + Theme.u(8)) * (1 - pull.expand)
                    anchors.verticalCenter: parent.verticalCenter
                    glyph: "M12 20h9M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4z"
                    visible: !pull.shell.locked
                    onClicked: pull.editRequested()
                }
            }

            // The pull down on the panel, and the swipe up that folds and
            // closes it. Under the controls, so their own drags come first.
            DragHandler {
                id: drag
                target: null
                xAxis.enabled: false
                property real startExpand: 0
                property real startLift: 0
                property var samples: []
                onActiveChanged: {
                    if (active) {
                        pull.dragging = true
                        startExpand = pull.expand
                        startLift = pull.lift
                        samples = []
                    } else {
                        const now = Date.now()
                        const recent = samples.filter(p => now - p.t < 100)
                        const v = recent.length > 1 && recent[recent.length - 1].t > recent[0].t
                            ? (recent[recent.length - 1].y - recent[0].y) * 1000 / (recent[recent.length - 1].t - recent[0].t)
                            : 0
                        pull.dragging = false
                        pull.settle(v)
                    }
                }
                onTranslationChanged: {
                    if (!active) return
                    const dy = translation.y
                    const now = Date.now()
                    samples = samples.filter(p => now - p.t < 150).concat([{ t: now, y: dy }])
                    pull.track(startExpand, startLift, dy)
                }
            }

            ControlsCard {
                id: card
                x: Theme.u(12)
                y: header.y + header.height + Theme.u(14)
                width: parent.width - Theme.u(24)
                height: implicitHeight
                expand: pull.expand
                onSettingsRequested: (page, origin) => { if (!pull.shell.locked) pull.openSettingsPage(page, origin) }
            }

            // Folded: the notifications under the card. Opening, they slide
            // down past the buttons and fade into "N Notifications".
            Shade {
                id: notes
                width: parent.width
                readonly property real startY: card.y + card.height
                y: startY + (pull.height - startY) * pull.expand * 0.6
                height: Math.max(0, pull.height - Theme.u(10 + 5 + 8) - card.y - card.height)
                opacity: Math.max(0, 1 - pull.expand * 1.5)
                visible: opacity > 0 && !pull.shell.locked
                shown: pull.settled && pull.expand === 0
                bottomInset: Math.max(0, Keyboard.height - Theme.u(10 + 5 + 8))
                onCloseRequested: pull.closeRequested()
            }

            // Opened out: the hint 10pt over the home indicator, 13pt.
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height - Theme.u(10 + 5 + 10) - height
                text: "Swipe up to close"
                color: Theme.textSecondary
                font.family: Theme.fontUi
                font.weight: Theme.weight(Font.Normal)
                font.pixelSize: Theme.u(13)
                opacity: Math.max(0, pull.expand * 2 - 1)
            }
        }
    }

    // A drag on the open pull-down: down opens the card out; up folds it
    // back, then takes the pull-down away with the finger. dy is the drag
    // so far, in pixels.
    readonly property real expandTravel: Math.max(Theme.u(120), card.openHeight - card.foldedHeight + Theme.u(160))
    function track(startExpand, startLift, dy) {
        if (startLift > 0) {
            liftSpring.follow(Math.max(0, Math.min(1, startLift - dy / height)))
            return
        }
        const e = startExpand + dy / expandTravel
        // A swipe up on the opened card folds it and stops there; the next
        // one takes the pull-down away.
        if (e >= 0 || startExpand > 0) {
            expandSpring.follow(Math.max(0, Math.min(1, e)))
            liftSpring.jump(0)
        } else {
            expandSpring.jump(0)
            liftSpring.follow(Math.min(1, -e * expandTravel / height))
        }
    }
    // v in pixels a second, positive downwards.
    function settle(v) {
        const fast = Theme.u(350)
        if (lift > 0) {
            if (lift > 0.12 || v < -fast) {
                closeRequested()
            } else {
                liftSpring.release(0, -v / height)
            }
            return
        }
        const target = v > fast ? 1 : v < -fast ? 0 : (expand > 0.5 ? 1 : 0)
        expandSpring.release(target, v / expandTravel)
        if (shell) shell.panel = target === 1 ? "controls" : "shade"
    }
}
