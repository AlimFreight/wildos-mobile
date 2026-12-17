import QtQuick
import QtCore
import QtQuick.Effects
import WildShell
import WildShell.Backend
import Wild.Ui as WUi

// Lock screen ("Lock screen" board, customised from the "Lock screen
// style" board). Swipe up anywhere (or tap) to unlock: the lock follows the
// finger 1:1 and fades (opacity 1 + dy / 700, never below 0.3) while the PIN
// pad rises from below (polish doc L8). Past 110pt, or flicked up, it goes
// on at the finger's speed; otherwise it springs back. The PIN pad asks for
// the user's PIN, laid out as the start-up unlock screen (Unlock board).
Item {
    id: lock
    // The shell (Main.qml), for the pull-down over the lock screen.
    property var shell
    signal unlocked()
    // The right PIN: the lock is about to fade, home may come up under it.
    signal leaving()
    signal hidden()

    property real dragY: 0
    property bool dragging: false
    property string stage: "lock" // lock, pin, leaving
    // How many digits are in, never which, for the state trace.
    readonly property int pinLength: entry.pin.length
    // What takes the secret: the PIN pad, a password field or the pattern
    // (Settings > Security > Screen lock, lock/type).
    readonly property string lockType: Power.lockType
    readonly property Item entry: lockType === "password" ? passwordPad : lockType === "pattern" ? patternPad : pinPad
    // Wrong PINs in a row and the wait they earn (behaviour spec, PIN
    // entry): 5 wait 30 s, 10 a minute, 15 five, 20 fifteen, 25 and every 5
    // after an hour. Kept on disk, so a restart does not reset it; a right
    // PIN does.
    property int failures: 0
    property int waitLeft: 0
    readonly property bool waiting: waitLeft > 0
    property Settings kept: Settings {
        category: "lock"
        property int failures: 0
        property real waitUntil: 0
    }
    function waitFor(n) {
        if (n < 5 || n % 5 !== 0) return 0
        return n === 5 ? 30 : n === 10 ? 60 : n === 15 ? 300 : n === 20 ? 900 : 3600
    }
    function startWait(until) {
        waitLeft = Math.max(0, Math.ceil((until - Date.now()) / 1000))
        if (waitLeft > 0) waitTimer.start()
    }
    Component.onCompleted: {
        failures = kept.failures
        if (kept.waitUntil > Date.now()) startWait(kept.waitUntil)
        traceFingerprint()
    }
    // Lockdown from the power menu: notifications stay hidden until the
    // PIN is typed.
    property bool lockdown: false
    // The phone is locked and this is on screen (Main.qml).
    property bool active: false

    // Fingerprint (behaviour spec, Lock states and PIN entry). Refused after
    // a restart until the PIN has been typed once (the login keyring opens
    // with the PIN only), after Lockdown, after 5 fingers that did not
    // match, while the sensor has locked itself, and 48 hours after the PIN
    // was last typed. Each of these ends with the next right PIN.
    property bool pinSinceStart: System.startUnlocked
    property int fpFailures: 0
    property bool fpLockedOut: false
    property bool fpTooOld: false
    // fprintd or the bridge failed this time round; tried again next lock.
    property bool fpBroken: false
    readonly property bool fpAllowed: Fingerprint.available && Fingerprint.enrolled > 0 && Power.fingerprintUnlock
                                      && pinSinceStart && !lockdown && !fpTooOld && fpFailures < 5
                                      && !fpLockedOut && !fpBroken
    // Why fingerprint unlock is on or off, each time that changes: the
    // first thing to read when the sensor does nothing.
    LoggingCategory {
        id: fpLog
        name: "wild.shell.fingerprint"
    }
    function traceFingerprint() {
        console.info(fpLog, "unlock " + (fpAllowed ? "on" : "off") + ": available=" + Fingerprint.available
                     + " sensor=" + Fingerprint.hasSensor + " enrolled=" + Fingerprint.enrolled
                     + " setting=" + Power.fingerprintUnlock + " pinSinceStart=" + pinSinceStart
                     + " lockdown=" + lockdown + " tooOld=" + fpTooOld + " failures=" + fpFailures
                     + " lockedOut=" + fpLockedOut + " broken=" + fpBroken)
    }
    onFpAllowedChanged: traceFingerprint()
    // A capture needs a lit panel: on wake, then a touch.
    // The approval sheet takes the sensor while a computer's request is up:
    // approving never unlocks the phone.
    readonly property bool fpWanted: active && fpAllowed && stage !== "leaving" && Power.screenOn && !Power.fading
                                     && !Approvals.pending
    onFpWantedChanged: fpWanted ? Fingerprint.start() : Fingerprint.stop()
    // For the state trace: off, waiting (claiming) or on.
    readonly property string fpState: !fpWanted ? "off" : Fingerprint.verifying ? "on" : "waiting"
    // What the last touch said, for a moment (lock face and PIN pad).
    property string fpNotice: ""
    Timer { id: fpNoticeTimer; interval: 1600; onTriggered: lock.fpNotice = "" }
    function noticeFingerprint(text) {
        fpNotice = text
        fpNoticeTimer.restart()
    }

    // The sensor in this item's coordinates: the bridge gives panel pixels,
    // and the lock covers the panel.
    readonly property real fpScale: Fingerprint.panelWidth > 0 ? width / Fingerprint.panelWidth : 0
    readonly property real fpX: Fingerprint.sensorX * fpScale
    readonly property real fpY: Fingerprint.sensorY * fpScale
    readonly property real fpR: Fingerprint.sensorRadius * fpScale
    // Nothing that takes a touch may sit over the sensor on the lock face:
    // its cards stop this far above it. The PIN pad is a screen of its own
    // (PIN entry board) and keeps its place.
    readonly property real fpClearTop: Fingerprint.hasSensor && height > width ? fpY - fpR - Theme.u(18) : height
    // The PIN entry board: the fingerprint button over the sensor on the
    // lock face; on the PIN screen only a small mark in its footer.
    readonly property bool fpSpot: fpWanted && Fingerprint.hasSensor && stage === "lock" && Power.fingerprintShowSensor

    Connections {
        target: Fingerprint
        function onMatched() {
            if (lock.stage === "leaving" || !lock.active || Approvals.pending) return
            lock.fpFailures = 0
            lock.stage = "leaving"
            Haptics.success()
            if (Motion.reduced) leave.restart()
            else fpRipple.restart()
        }
        function onNoMatch() {
            lock.fpFailures += 1
            Haptics.error()
            if (!Motion.reduced) spotShake.restart()
            lock.noticeFingerprint(lock.fpFailures >= 5 ? qsTr("Use your PIN") : qsTr("Not recognised"))
        }
        function onRetry(why) {
            lock.noticeFingerprint(why === "verify-swipe-too-short" ? qsTr("Hold a little longer") : qsTr("Try again"))
        }
        function onLockedOut() {
            lock.fpLockedOut = true
            Haptics.error()
            lock.noticeFingerprint(qsTr("Use your PIN"))
        }
        function onFailed() { lock.fpBroken = true }
    }
    // The camera shortcut: the secure camera over the lock (ButtonActions).
    signal cameraRequested()
    signal emergencyRequested()

    PreviewData { id: preview }

    function reset() {
        stage = "lock"
        dragY = 0
        entry.clear()
        pinMessage.failed = false
        lock.opacity = 1
        lock.scale = 1
        lift.jump(0)
        fpBroken = false
        fpNotice = ""
        fpTooOld = Power.pinTooOld()
        Fingerprint.refresh()
    }

    // velocity: the finger's, when a swipe let go.
    function startUnlock(velocity) {
        stage = "pin"
        lift.release(-lock.height, velocity)
        entry.clear()
        if (lock.lockType === "password") passwordInput.forceActiveFocus()
        else entry.forceActiveFocus()
    }
    function cancelPin() {
        stage = "lock"
        pinMessage.failed = false
        lift.release(0)
    }

    // 15 s untouched on the PIN pad, or the screen going off, and it goes
    // back to the lock screen with the digits cleared.
    Timer {
        id: padIdle
        interval: 15000
        running: lock.stage === "pin" && !lock.waiting
        onTriggered: { entry.clear(); lock.cancelPin() }
    }
    Connections {
        target: lock.entry
        function onPinChanged() { if (padIdle.running) padIdle.restart() }
    }
    Connections {
        target: Power
        function onScreenOnChanged() {
            if (!Power.screenOn) {
                entry.clear()
                if (lock.stage === "pin") lock.cancelPin()
            }
        }
    }

    // The lock face's lift: follows the finger, then springs on.
    Spring {
        id: lift
        token: Motion.panel
        to: 0
    }

    // The count is the phone's, wherever the PIN was typed: the power
    // menu's PIN (Require PIN to power off) counts here too.
    function rightPin(length) {
        pinSinceStart = true
        fpFailures = 0
        fpLockedOut = false
        fpTooOld = false
        failures = 0
        kept.failures = 0
        kept.waitUntil = 0
        Power.pinUsed(length)
    }
    function wrongPin() {
        failures += 1
        kept.failures = failures
        const wait = waitFor(failures)
        if (wait > 0) {
            kept.waitUntil = Date.now() + wait * 1000
            startWait(kept.waitUntil)
        }
    }
    Connections {
        target: Auth
        function onSucceeded() {
            // The sensor's own count of failed touches is cleared by the
            // bridge only after the PIN (README, Lockout): after the first
            // PIN since start, or once a finger has failed or locked it.
            if (Fingerprint.available && Fingerprint.enrolled > 0
                    && (!lock.pinSinceStart || lock.fpFailures > 0 || lock.fpLockedOut))
                Fingerprint.resetLockout(entry.pin)
            lock.rightPin(lockType === "pin" ? entry.pin.length : 0)
            lock.lockdown = false
            lock.stage = "leaving"
            entry.accept()
            leave.restart()
        }
        function onFailed() {
            entry.shake()
            pinMessage.failed = true
            lock.wrongPin()
        }
    }
    Binding {
        target: Power
        property: "pinPadShown"
        value: lock.stage === "pin"
    }
    Timer {
        id: waitTimer
        interval: 1000
        repeat: true
        onTriggered: {
            lock.waitLeft = Math.max(0, Math.ceil((lock.kept.waitUntil - Date.now()) / 1000))
            if (lock.waitLeft <= 0) {
                stop()
                pinMessage.failed = false
            }
        }
    }

    // The lock face's media and notification cards stay above the sensor
    // while its mark shows there.
    // Not tied to the screen being on, so nothing jumps as it fades out.
    readonly property real faceClearTop: fpAllowed && Fingerprint.hasSensor && Power.fingerprintShowSensor ? fpClearTop : height

    // Clock faces, left to right as on the customise page.
    FontLoader { id: fraunces; source: "qrc:/qt/qml/WildShell/assets/fonts/Fraunces-Variable.ttf" }
    FontLoader { id: nunito; source: "qrc:/qt/qml/WildShell/assets/fonts/Nunito-Variable.ttf" }
    readonly property var faces: [
        { family: Theme.fontClock, weight: Font.ExtraLight, spacing: -0.05 },
        { family: Theme.fontClock, weight: Font.Bold, spacing: -0.04 },
        { family: fraunces.name !== "" ? fraunces.name : "serif", weight: Font.Normal, spacing: -0.03 },
        { family: nunito.name !== "" ? nunito.name : Theme.fontUi, weight: Font.Bold, spacing: -0.02 }
    ]
    readonly property var face: faces[Style.lockClockStyle] || faces[0]

    readonly property int noteCount: Notifications.count === 0 ? preview.notifications
        : Style.lockNotifications === "hide-silent" ? Notifications.alertingCount : Notifications.count
    readonly property bool hasMedia: (Media.available && Style.lockMedia) || preview.media !== null

    // Waking: the wallpaper settles from 1.04 to 1 as the black lifts
    // (Main.qml's fade), and the clock fades in place without moving.
    Wallpaper {
        anchors.fill: parent
        dimTop: 0.21
        dimBottom: 0.30
        scale: settle.value
    }
    Spring {
        id: settle
        token: Motion.spatialSlow
        precision: 0.0005
        to: 1
    }
    Connections {
        target: Power
        function onScreenOnChanged() {
            if (Power.screenOn && !Motion.reduced) {
                settle.jump(1.04)
                settle.release(1)
            }
        }
    }

    // Everything on the lock face moves together with the finger.
    Item {
        id: face
        width: parent.width
        height: parent.height
        y: lift.value
        opacity: Math.max(lock.stage === "lock" ? 0.3 : 0, 1 + lift.value / Theme.u(700))

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(92)
            spacing: Theme.u(6)
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Clock.date
                color: Theme.wallText
                font.family: Theme.fontClock
                font.pixelSize: Theme.u(17)
                font.weight: Theme.weight(Font.Medium)
                style: Text.Raised
                styleColor: Qt.rgba(0, 0, 0, 0.12)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Clock.time
                color: Style.lockClockColour
                font.family: lock.face.family
                font.pixelSize: Theme.u(120)
                font.weight: Theme.weight(lock.face.weight)
                font.letterSpacing: lock.face.spacing * Theme.u(120)
                lineHeight: Theme.u(120)
                lineHeightMode: Text.FixedHeight
                verticalAlignment: Text.AlignVCenter
            }
        }

        // What is playing (Lock board: a 52pt pill at 548).
        Rectangle {
            id: mediaPill
            visible: lock.hasMedia
            readonly property bool live: Media.available
            anchors.horizontalCenter: parent.horizontalCenter
            // Under the notifications when there are some, else where the
            // Lock board puts it; always above the sensor.
            y: notes.visible ? Math.min(notes.y + notes.height + Theme.u(12), lock.faceClearTop - height)
                             : Math.min(Theme.u(548), lock.faceClearTop - height)
            height: Theme.u(52)
            width: mediaRow.width + Theme.u(16)
            radius: Theme.radiusControl
            color: Theme.wallSurface1

            Row {
                id: mediaRow
                x: Theme.u(8)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(12)
                ArtBlob {
                    width: Theme.u(36)
                    height: width
                    anchors.verticalCenter: parent.verticalCenter
                    angle: 200
                    centre: Qt.point(0.5, 0.5)
                    stops: ["#ff8a8a", "#7b5cff", "#4fc3f7", "#ff8a8a"]
                    source: mediaPill.live ? Media.artUrl : ""
                    Rectangle {
                        anchors.centerIn: parent
                        width: Theme.u(10)
                        height: width
                        radius: width / 2
                        color: "#1d1e21"
                        visible: parent.source === ""
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        text: mediaPill.live ? Media.title : preview.media ? preview.media.title : ""
                        width: Math.min(implicitWidth, Theme.u(200))
                        elide: Text.ElideRight
                        color: Theme.wallText
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(15)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                    Text {
                        text: mediaPill.live ? (Media.artist !== "" ? Media.artist : Media.player)
                                             : preview.media ? preview.media.where : ""
                        width: Math.min(implicitWidth, Theme.u(200))
                        elide: Text.ElideRight
                        color: Theme.wallText
                        opacity: 0.8
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(13)
                    }
                }
                // Level bars, still while paused.
                Item {
                    width: Theme.u(6 + 5 * 3 + 4 * 3 + 10)
                    height: Theme.u(18)
                    anchors.verticalCenter: parent.verticalCenter
                    Row {
                        x: Theme.u(6)
                        anchors.bottom: parent.bottom
                        spacing: Theme.u(3)
                        Repeater {
                            model: [8, 16, 11, 18, 6]
                            Rectangle {
                                required property int modelData
                                required property int index
                                readonly property bool playing: mediaPill.live ? Media.playing : true
                                anchors.bottom: parent.bottom
                                width: Theme.u(3)
                                height: Theme.u(playing ? modelData : 4)
                                radius: Theme.u(2)
                                color: Theme.wallAccentText
                            }
                        }
                    }
                }
            }
            // A pointer handler, so a swipe that starts here still unlocks.
            TapHandler {
                onTapped: if (mediaPill.live) Media.playPause()
            }
        }

        // Notifications while locked, as private as style.conf says: count
        // (how many only, the default), hide-details (which app), show-all,
        // hide-silent (show-all without the low urgency ones) or none. They
        // start just under the clock and the area stops above the
        // fingerprint sensor wherever the phone has it, fading out at that
        // edge (Lock board: from 336, at most 270, the last 18% fading).
        Item {
            id: notes
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.u(16)
            anchors.rightMargin: Theme.u(16)
            y: Theme.u(336)
            readonly property real cap: Math.max(0, Math.min(Theme.u(270),
                lock.faceClearTop - Theme.u(16) - y - (lock.hasMedia ? Theme.u(52 + 12) : 0)))
            readonly property real wanted: mode === "count" ? Theme.u(70) : rows.height
            readonly property bool overflowing: wanted > cap
            height: Math.min(wanted, cap)
            clip: true
            visible: lock.noteCount > 0 && !lock.lockdown && mode !== "none" && cap > Theme.u(40)
            readonly property string mode: Notifications.count > 0 ? Style.lockNotifications : "count"

            // The fade at the cap: the content drawn through a mask that is
            // opaque to 82% of the height and clear at the bottom edge.
            layer.enabled: overflowing
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: fadeMask
            }
            Item {
                id: fadeMask
                width: notes.width
                height: notes.height
                visible: false
                layer.enabled: true
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0.82; color: "#ffffffff" }
                        GradientStop { position: 1.0; color: "#00ffffff" }
                    }
                }
            }

            Rectangle {
                visible: notes.mode === "count"
                width: parent.width
                height: Theme.u(70)
                radius: Theme.u(22)
                color: "#1a1d23"
                Item {
                    id: bell
                    x: Theme.u(16)
                    width: Theme.u(24)
                    height: width
                    anchors.verticalCenter: parent.verticalCenter
                    Glyph {
                        color: Theme.wallText
                        anchors.centerIn: parent
                        size: Theme.u(22)
                        path: "M6 8a6 6 0 0 1 12 0c0 7 3 9 3 9H3s3-2 3-9M10.3 21a1.94 1.94 0 0 0 3.4 0"
                    }
                }
                Column {
                    x: Theme.u(16 + 24 + 12)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(2)
                    Text {
                        text: lock.noteCount === 1 ? "1 notification" : lock.noteCount + " notifications"
                        color: Theme.wallText
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.u(16)
                        font.weight: Theme.weight(Font.DemiBold)
                    }
                    Text {
                        text: "Unlock to view"
                        color: Theme.wallText
                        opacity: 0.8
                        font.family: Theme.fontUi
                        font.weight: Theme.weight(Font.Normal)
                        font.pixelSize: Theme.u(14)
                    }
                }
            }

            // Every notification, newest first, as far as the area goes.
            Column {
                id: rows
                visible: notes.mode !== "count"
                width: parent.width
                spacing: Theme.u(8)
                Repeater {
                    model: Notifications
                    delegate: Rectangle {
                        required property bool silent
                        required property string appName
                        required property string summary
                        required property string body
                        required property string time
                        required property string desktopEntry
                        readonly property string app: desktopEntry !== "" ? desktopEntry : appName
                        // Settings > Notifications > Sensitive notifications off
                        // (the default): a one-time code or password reset is
                        // never readable on the lock screen, whatever else shows.
                        readonly property bool sensitive: !Style.lockSensitive
                            && /\b(code|otp|passcode|password|verification|verify|2fa|login|sign[- ]in)\b/i.test(summary + " " + body)
                            && /\b\d{4,8}\b/.test(summary + " " + body)
                        readonly property bool shows: (notes.mode === "show-all" || notes.mode === "hide-silent") && !sensitive
                        visible: !(silent && notes.mode === "hide-silent")
                        width: rows.width
                        height: Theme.u(64)
                        radius: Theme.u(22)
                        color: "#1a1d23"
                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.u(16)
                            anchors.rightMargin: Theme.u(16)
                            spacing: Theme.u(12)
                            AppIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                size: Theme.u(34)
                                shadow: false
                                source: Apps.icon(app)
                            }
                            Column {
                                width: parent.width - Theme.u(46)
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Theme.u(1)
                                Item {
                                    width: parent.width
                                    height: who.implicitHeight
                                    Text {
                                        id: who
                                        width: parent.width - Theme.u(50)
                                        text: shows && summary !== "" ? summary : Apps.name(app)
                                        textFormat: Text.PlainText
                                        color: Theme.wallText
                                        opacity: 0.8
                                        font.family: Theme.fontUi
                                        font.weight: Theme.weight(Font.Normal)
                                        font.pixelSize: Theme.u(13)
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        anchors.right: parent.right
                                        text: time
                                        color: Theme.wallText
                                        opacity: 0.8
                                        font.family: Theme.fontUi
                                        font.weight: Theme.weight(Font.Normal)
                                        font.pixelSize: Theme.u(13)
                                    }
                                }
                                Text {
                                    width: parent.width
                                    text: shows ? (body !== "" ? body : summary) : "Contents hidden"
                                    textFormat: Text.PlainText
                                    color: Theme.wallText
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.u(15)
                                    font.weight: Theme.weight(shows ? Font.Normal : Font.DemiBold)
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }

        // Torch, swipe hint, camera. A shortcut shows when it is switched on
        // in style.conf and the phone has the hardware for it.
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.u(28)
            anchors.rightMargin: Theme.u(28)
            anchors.bottomMargin: Theme.u(26)
            height: Theme.u(60)

            RoundButton {
                anchors.left: parent.left
                glyph: Glyphs.torch
                on: System.torch
                visible: Style.lockShortcutTorch && System.hasTorch
                onClicked: System.torch = !System.torch
            }

            // The PIN entry board: a chevron that bobs over the hint, so the
            // way in reads without words. Still under reduced motion.
            Column {
                anchors.centerIn: parent
                spacing: Theme.u(2)
                Glyph {
                    color: Theme.wallText
                    id: hintArrow
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: lock.fpNotice === ""
                    path: "M6 15l6-6 6 6"
                    size: Theme.u(18)
                    property real bob: 0
                    transform: Translate { y: -Theme.u(5) * hintArrow.bob }
                    opacity: 0.7 + 0.3 * bob
                    SequentialAnimation on bob {
                        // Not with the screen off: the phone locks as it goes dark, and
                        // these pulses ran on there all night, keeping the shell busy.
                        running: lock.stage === "lock" && lock.visible && Power.screenOn && !Theme.reducedMotion
                        loops: Animation.Infinite
                        NumberAnimation { from: 0; to: 1; duration: 900; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 1; to: 0; duration: 900; easing.type: Easing.InOutSine }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: lock.fpNotice !== "" ? lock.fpNotice : qsTr("Swipe up for PIN")
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(14)
                    font.weight: Theme.weight(Font.Medium)
                }
            }

            RoundButton {
                anchors.right: parent.right
                glyph: Glyphs.camera
                // The secure camera comes with Wild OS Camera.
                visible: Style.lockShortcutCamera && Apps.count >= 0 && Apps.installed("org.wildos.Camera")
                onClicked: lock.cameraRequested()
            }
        }
    }

    // Settings > Lock screen > Show controls: a pull down from the top edge
    // brings the pull-down's tiles over the lock screen, as from home.
    Item {
        id: topPull
        visible: Style.lockControls && lock.stage === "lock" && !!lock.shell
        width: parent.width
        height: Theme.u(32)
        z: 10
        DragHandler {
            target: null
            xAxis.enabled: false
            dragThreshold: 1
            property real dy: 0
            onActiveChanged: {
                if (active) {
                    dy = 0
                    lock.shell.panelDrag = 0.001
                    lock.shell.panelPulling = "shade"
                } else {
                    if (dy > Theme.u(56)) lock.shell.panel = "shade"
                    lock.shell.panelDrag = 0
                    lock.shell.panelPulling = ""
                }
            }
            onTranslationChanged: if (active) {
                dy = translation.y
                lock.shell.panelDrag = Math.max(0.001, Math.min(1, dy / Math.max(1, lock.height)))
            }
        }
    }

    DragHandler {
        id: swipe
        target: null
        enabled: lock.stage === "lock"
        xAxis.enabled: false
        property bool past: false
        onActiveChanged: {
            if (active) {
                lock.dragging = true
                past = false
            } else {
                lock.dragging = false
                const d = lock.dragY
                lock.dragY = 0
                // A flick up goes even short of the line (M3).
                if (d < -Theme.u(Theme.unlockDistance) || lift.velocity < -Theme.u(900)) lock.startUnlock(lift.velocity)
                else lift.release(0)
            }
        }
        onTranslationChanged: if (active) {
            lock.dragY = Math.min(0, translation.y)
            lift.follow(lock.dragY)
            const p = lock.dragY < -Theme.u(Theme.unlockDistance)
            if (p !== past) {
                past = p
                Haptics.crossed(p)
            }
        }
    }
    // A tap asks for the PIN; a double tap on the empty face turns the
    // screen off instead, so the first tap waits a moment to see which.
    TapHandler {
        enabled: lock.stage === "lock"
        onTapped: (point) => {
            const p = mediaPill.mapFromItem(lock, point.position.x, point.position.y)
            if (mediaPill.visible && mediaPill.contains(p)) return
            if (secondTap.running) {
                secondTap.stop()
                Power.turnScreenOff()
            } else {
                secondTap.restart()
            }
        }
    }
    Timer {
        id: secondTap
        interval: 300
        onTriggered: if (lock.stage === "lock") lock.startUnlock()
    }

    // PIN entry ("PIN entry" board), rising from below as the lock face
    // lifts: the keypad over the wallpaper, blurred and dimmed.
    Item {
        id: pinLayer
        width: parent.width
        height: parent.height
        y: Math.max(0, lock.height + lift.value)
        visible: y < lock.height
        clip: true

        Wallpaper {
            id: pinWall
            anchors.fill: parent
            visible: false
            dimTop: 0
            dimBottom: 0
        }
        MultiEffect {
            source: pinWall
            anchors.fill: parent
            scale: 1.06
            blurEnabled: true
            blur: 1
            blurMax: 44
        }
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(8 / 255, 9 / 255, 11 / 255, 0.45)
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(112)
            spacing: Theme.u(10)

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(44)
                height: width
                radius: Theme.u(14)
                color: Qt.rgba(1, 1, 1, 0.12)
                Glyph {
                    color: Theme.wallText
                    anchors.centerIn: parent
                    size: Theme.u(22)
                    path: Glyphs.lock
                }
            }
            Text {
                id: pinMessage
                property bool failed: false
                anchors.horizontalCenter: parent.horizontalCenter
                width: pinLayer.width - Theme.u(64)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: lock.waiting ? qsTr("Try again in %1").arg(Math.floor(lock.waitLeft / 60) + ":" + String(lock.waitLeft % 60).padStart(2, "0"))
                    : failed ? (lock.lockType === "password" ? qsTr("Wrong password")
                                : lock.lockType === "pattern" ? qsTr("Wrong pattern") : qsTr("Wrong PIN"))
                    : lock.fpNotice !== "" ? lock.fpNotice
                    : lock.failures > 0 ? qsTr("Try again")
                    : lock.lockType === "password" ? qsTr("Enter password")
                    : lock.lockType === "pattern" ? qsTr("Draw your pattern")
                    : qsTr("Enter PIN")
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(20)
                font.weight: Theme.weight(Font.DemiBold)
            }
        }

        PinPad {
            id: pinPad
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(112 + 44 + 10 + 26 + 26)
            busy: Auth.busy
            visible: !lock.waiting && lock.lockType === "pin"
            focus: lock.stage === "pin" && lock.lockType === "pin"
            onSubmitted: (pin) => Auth.check(pin)
            onPinChanged: if (pin.length > 0) pinMessage.failed = false
        }

        WUi.PatternPad {
            id: patternPad
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(112 + 44 + 10 + 26 + 26)
            width: Theme.u(282)
            height: width
            busy: Auth.busy
            visible: !lock.waiting && lock.lockType === "pattern"
            showLine: !Style.lockHideKeyPresses
            dotColour: Theme.wallText
            lineColour: Theme.accent
            onPointAdded: { Haptics.tick(); pinMessage.failed = false }
            onSubmitted: (pin) => Auth.check(pin)
            onTooShort: { Haptics.error(); pinMessage.failed = true }
        }

        // A password: typed on the on-screen keyboard, sent with its Enter.
        Item {
            id: passwordPad
            property alias pin: passwordInput.text
            function clear() { passwordInput.text = "" }
            function shake() { Haptics.error(); passwordInput.text = "" }
            function accept() { Haptics.success() }
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(112 + 44 + 10 + 26 + 26)
            width: pinLayer.width - Theme.u(64)
            height: Theme.u(52)
            visible: !lock.waiting && lock.lockType === "password"
            Rectangle {
                anchors.fill: parent
                radius: Theme.u(14)
                color: Qt.rgba(1, 1, 1, 0.12)
            }
            TextInput {
                id: passwordInput
                anchors.fill: parent
                anchors.leftMargin: Theme.u(16)
                anchors.rightMargin: Theme.u(16)
                verticalAlignment: TextInput.AlignVCenter
                echoMode: TextInput.Password
                passwordMaskDelay: Style.lockHideKeyPresses ? 0 : 600
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(18)
                focus: lock.stage === "pin" && lock.lockType === "password"
                enabled: !Auth.busy
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhHiddenText
                onTextChanged: if (text.length > 0) pinMessage.failed = false
                onAccepted: if (text.length > 0) Auth.check(text)
            }
        }

        // Emergency call on the left, Back (to the lock face) on the right.
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.u(34)
            anchors.rightMargin: Theme.u(34)
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(36)
            height: Theme.u(44)
            Text {
                anchors.left: parent.left
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                leftPadding: Theme.u(10)
                rightPadding: Theme.u(10)
                text: qsTr("Emergency call")
                color: "#ff8a80"
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
                font.weight: Theme.weight(Font.DemiBold)
                TapHandler { onTapped: lock.emergencyRequested() }
            }
            Text {
                anchors.right: parent.right
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                leftPadding: Theme.u(10)
                rightPadding: Theme.u(10)
                text: qsTr("Back")
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
                font.weight: Theme.weight(Font.DemiBold)
                TapHandler { onTapped: lock.cancelPin() }
            }
        }
    }

    // The lock face's fingerprint button (PIN entry board), where the
    // panel's sensor really is: a faint disc with a ring that grows out of
    // it and fades, every 2.2 s. Hidden while a finger is on it: the
    // panel's own bright circle takes over there.
    Item {
        id: sensorSpot
        objectName: "fingerprint-spot"
        x: lock.fpX - width / 2
        y: lock.fpY - height / 2
        width: Theme.u(72)
        height: width
        opacity: lock.fpSpot && !Fingerprint.finger ? 1 : 0
        visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing } }
        transform: Translate { id: spotX }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: Qt.rgba(1, 1, 1, 0.06)
        }
        Rectangle {
            id: spotRing
            anchors.centerIn: parent
            width: parent.width
            height: width
            radius: width / 2
            color: "transparent"
            border.width: Theme.u(1.5)
            border.color: Qt.rgba(1, 1, 1, 0.5)
            opacity: 0
            ParallelAnimation {
                running: sensorSpot.visible && Power.screenOn && !Theme.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { target: spotRing; property: "scale"; from: 0.8; to: 1.6; duration: 2200; easing.type: Easing.OutCubic }
                NumberAnimation { target: spotRing; property: "opacity"; from: 0.6; to: 0; duration: 2200; easing.type: Easing.OutCubic }
            }
        }
        FingerprintMark {
            anchors.centerIn: parent
            size: Theme.u(40)
            color: "#ffffff"
        }
    }
    // A finger that did not match: the mark shakes as the dots do for a
    // wrong PIN, three swings over 420 ms.
    SequentialAnimation {
        id: spotShake
        NumberAnimation { target: spotX; property: "x"; to: -Theme.u(10); duration: 63; easing.type: Easing.OutSine }
        NumberAnimation { target: spotX; property: "x"; to: Theme.u(8); duration: 84; easing.type: Easing.InOutSine }
        NumberAnimation { target: spotX; property: "x"; to: -Theme.u(5); duration: 84; easing.type: Easing.InOutSine }
        NumberAnimation { target: spotX; property: "x"; to: Theme.u(3); duration: 84; easing.type: Easing.InOutSine }
        NumberAnimation { target: spotX; property: "x"; to: 0; duration: 105; easing.type: Easing.InSine }
    }

    // Unlocked by a finger: a ripple spreads from the sensor, then the lock
    // grows and fades as home rises (behaviour spec, Transitions).
    Rectangle {
        id: ripple
        property real size: 0
        x: lock.fpX - size / 2
        y: lock.fpY - size / 2
        width: size
        height: size
        radius: size / 2
        color: "transparent"
        border.width: Theme.u(3)
        border.color: Theme.accent
        opacity: 0
    }
    SequentialAnimation {
        id: fpRipple
        ParallelAnimation {
            NumberAnimation { target: ripple; property: "size"; from: lock.fpR * 2; to: Math.hypot(lock.width, lock.height) * 1.2; duration: 520; easing.type: Easing.OutCubic }
            SequentialAnimation {
                NumberAnimation { target: ripple; property: "opacity"; from: 0; to: 0.9; duration: 60 }
                NumberAnimation { target: ripple; property: "opacity"; to: 0; duration: 460; easing.type: Easing.InQuad }
            }
            SequentialAnimation {
                PauseAnimation { duration: 120 }
                ScriptAction { script: leave.restart() }
            }
        }
    }

    // One status bar over the face and the PIN pad: it stays put while the
    // face lifts and the pad rises, as on the PIN entry board.
    StatusBar {
        anchors.left: parent.left
        anchors.right: parent.right
        locked: true
    }

    // L5: the lock grows past the screen as it fades, while home comes up
    // to meet it (Home.qml).
    SequentialAnimation {
        id: leave
        PauseAnimation { duration: Motion.none ? 0 : 90 }
        ScriptAction { script: lock.leaving() }
        ParallelAnimation {
            NumberAnimation { target: lock; property: "scale"; to: Motion.reduced ? 1 : 1.08; duration: Motion.effectsSlowMs; easing.type: Easing.OutCubic }
            NumberAnimation { target: lock; property: "opacity"; to: 0; duration: Motion.effectsDefaultMs; easing.type: Motion.effectsEasing }
        }
        ScriptAction {
            script: {
                lock.unlocked()
                lock.hidden()
            }
        }
    }
}
