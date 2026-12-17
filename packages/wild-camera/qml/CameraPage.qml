import QtQuick
import QtMultimedia
import QtQuick.Effects
import Wild.Ui
import WildCamera.Backend

Item {
    id: page
    property Item pageStack

    readonly property color gold: "#ffd27a"
    // y of the board's top edge in this window (see Main.qml).
    readonly property real boardTop: Theme.topInset - Theme.u(Theme.statusBar)
    function by(v) { return boardTop + Theme.u(v) }

    property string mode: "Photo"
    property int timerSeconds: 0
    property int countdown: 0
    property int deviceIndex: 0
    property real zoom: 1
    property bool flashing: false
    property string note: ""
    // Exposure compensation in EV; a new tap to focus sets it back to 0.
    property real ev: 0
    // The modes on the strip (Camera board), left to right.
    readonly property var modeKeys: ["Night", "Portrait", "Photo", "Video", "Pro"]
    readonly property var modeTitles: ({ Night: qsTr("Night"), Portrait: qsTr("Portrait"), Photo: qsTr("Photo"),
                                         Video: qsTr("Video"), Pro: qsTr("Pro") })
    // The modes on the strip under the viewfinder (Custom modes, as on the
    // OnePlus 6T); the grid always has them all. A mode picked from the
    // grid joins the strip while it is in use, so a swipe can leave it.
    readonly property var stripKeys: modeKeys.filter(k => stripModes.indexOf(k) >= 0 || k === "Photo" || k === mode)

    // Settings (CameraSettings.qml), kept in camera.conf.
    property string grid: Backend.setting("grid", "3x3")
    property bool shutterSound: Backend.setting("shutterSound", true)
    property bool mirrorFront: Backend.setting("mirrorFront", false)
    property int videoLines: Backend.setting("videoLines", 1080)
    property bool volumeKeyShutter: Backend.setting("volumeKeyShutter", true)
    // A new key: the old one listed the modes before Night and Pro.
    property var stripModes: Backend.setting("modes", ["Night", "Portrait", "Photo", "Video", "Pro"])
    property bool quickCapture: Backend.setting("quickCapture", false)
    property bool smartDetection: Backend.setting("smartDetection", false)
    property string flash: Backend.setting("flash", "off")
    function setSetting(key, value) {
        Backend.setSetting(key, value)
        page[key] = value
    }

    // libcamera when it finds cameras (the Pixel 6, whose raw sensors Qt
    // Multimedia cannot open); Qt Multimedia otherwise.
    readonly property bool lc: Libcamera.count > 0
    readonly property int cameraCount: lc ? Libcamera.count : devices.videoInputs.length
    readonly property bool hasCamera: cameraCount > 0
    readonly property bool allowed: Backend.cameraAllowed
    readonly property bool running: lc ? Libcamera.running : camera.active && camera.error === Camera.NoError
    readonly property string cameraError: lc ? Libcamera.error : camera.error !== Camera.NoError ? camera.errorString : ""
    readonly property bool recording: lc ? Libcamera.recording : recorder.recorderState !== MediaRecorder.StoppedState
    readonly property bool recordPaused: lc ? Libcamera.paused : recorder.recorderState === MediaRecorder.PausedState
    readonly property real recordedMs: lc ? Libcamera.recordedMs : recorder.duration
    readonly property real zoomMin: lc ? 1 : camera.minimumZoomFactor
    readonly property real zoomMax: lc ? Libcamera.maxZoom : camera.maximumZoomFactor
    readonly property bool canAdjustExposure: lc ? Libcamera.canAdjustExposure : true
    readonly property bool canShoot: running && countdown === 0

    Rectangle {
        anchors.fill: parent
        color: "#000000"
    }

    MediaDevices { id: devices }

    AudioInput { id: microphone }

    // A camera object exists only while there is a camera and it is allowed.
    // Made fresh each time, because Qt keeps the error from a camera created
    // with no device even after one appears.
    Instantiator {
        id: cameraMaker
        active: !page.lc && page.hasCamera && page.allowed
        delegate: Camera {
            cameraDevice: page.hasCamera ? devices.videoInputs[Math.min(page.deviceIndex, devices.videoInputs.length - 1)] : devices.defaultVideoInput
            // The camera runs only while it is allowed and on screen.
            active: page.hasCamera && page.allowed && page.visible && Qt.application.state === Qt.ApplicationActive
            zoomFactor: Math.max(minimumZoomFactor, Math.min(maximumZoomFactor, page.zoom))
            exposureCompensation: page.ev
            focusMode: isFocusModeSupported(Camera.FocusModeAuto) ? Camera.FocusModeAuto : Camera.FocusModeInfinity
            flashMode: page.flash === "on" ? Camera.FlashOn : page.flash === "auto" ? Camera.FlashAuto : Camera.FlashOff
        }
    }
    Camera { id: idleCamera; active: false }
    readonly property Camera camera: cameraMaker.object ? cameraMaker.object : idleCamera

    CaptureSession {
        id: session
        camera: cameraMaker.object
        imageCapture: ImageCapture {
            id: imageCapture
            onImageSaved: (id, path) => Backend.captured(path)
            onErrorOccurred: (id, error, message) => page.showNote(qsTr("The photo could not be saved"))
        }
        recorder: MediaRecorder {
            id: recorder
            onErrorOccurred: (error, message) => page.showNote(qsTr("The video could not be saved"))
        }
        // No microphone unless the user has allowed it; video is then silent.
        audioInput: Backend.microphoneAllowed ? microphone : null
        videoOutput: viewfinder
    }

    Binding {
        target: Libcamera
        property: "active"
        value: page.lc && page.allowed && page.visible && Qt.application.state === Qt.ApplicationActive
    }
    Binding { target: Libcamera; property: "index"; value: page.deviceIndex; when: page.lc }
    Binding { target: Libcamera; property: "exposureValue"; value: page.ev; when: page.lc }
    Binding { target: Libcamera; property: "zoom"; value: page.zoom; when: page.lc }
    Binding { target: Libcamera; property: "mirrorFront"; value: page.mirrorFront; when: page.lc }
    Binding { target: Libcamera; property: "flash"; value: page.flash; when: page.lc }
    Binding { target: Libcamera; property: "videoSink"; value: viewfinder.videoSink; when: page.lc }
    Connections {
        target: Libcamera
        function onSaved(path) { Backend.captured(path) }
        function onFailed(path) { page.showNote(qsTr("The photo could not be saved")) }
        function onRecordingSaved(path) { Backend.captured(path) }
        function onRecordingFailed(path) { page.showNote(qsTr("The video could not be saved")) }
    }

    // A short mechanical click, made for Wild OS (assets/shutter.wav).
    SoundEffect {
        id: shutterClick
        source: Qt.resolvedUrl("../assets/shutter.wav")
        volume: 0.6
    }

    CodeScanner {
        id: scanner
        videoSink: viewfinder.videoSink
        // Smart Content Detection reads codes in Photo too, and offers what
        // it finds without leaving the shot.
        active: page.mode === "Photo" && page.smartDetection && page.running
    }

    // Quick capture: a double press of the power key opens the camera and
    // takes a photo as soon as it can.
    // The mark is read every time the camera comes to the front, so a stale
    // one never fires later.
    property bool quickPending: false
    function checkQuick() {
        if (Backend.takePowerPress() && quickCapture) {
            if (mode !== "Photo") setMode("Photo")
            quickPending = true
            quickShot.restart()
        }
    }
    Component.onCompleted: checkQuick()
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state === Qt.ApplicationActive) page.checkQuick()
        }
    }
    // A moment once frames flow, for the exposure to find its level; given
    // up after a few seconds if the camera never starts.
    Timer {
        id: quickShot
        interval: 600
        repeat: true
        property int tries: 0
        onTriggered: {
            if (!page.quickPending || ++tries > 10) {
                page.quickPending = false
                tries = 0
                stop()
            } else if (page.canShoot) {
                page.quickPending = false
                tries = 0
                stop()
                page.shoot()
            }
        }
    }

    Connections {
        target: Backend
        function onShutterRequested() { page.shoot() }
    }

    function showNote(text) {
        note = text
        noteTimer.restart()
    }

    function shoot() {
        if (mode === "Video") {
            if (recording) {
                if (lc) Libcamera.stopRecording()
                else recorder.stop()
                return
            }
            if (!running) return
            if (lc) {
                Libcamera.startRecording(Backend.newVideoPath(), videoLines, Backend.microphoneAllowed)
                return
            }
            recorder.outputLocation = "file://" + Backend.newVideoPath()
            recorder.record()
            return
        }
        if (!canShoot) return
        if (timerSeconds > 0) {
            countdown = timerSeconds
            countdownTimer.start()
            return
        }
        capture()
    }

    function capture() {
        if (lc) Libcamera.capture(Backend.newPhotoPath())
        else imageCapture.captureToFile(Backend.newPhotoPath())
        if (shutterSound) shutterClick.play()
        flashing = true
        flashOff.restart()
    }

    function togglePause() {
        if (lc) Libcamera.setPaused(!recordPaused)
        else if (recordPaused) recorder.record()
        else recorder.pause()
    }

    function setMode(key) {
        if (recording || key === mode) return
        const was = mode
        mode = key
        proParam = ""
        // Portrait frames at 2x, as on the board; leaving it, back to 1x.
        if (key === "Portrait") zoom = Math.min(2, zoomMax)
        else if (was === "Portrait") zoom = 1
    }
    function stepMode(step) {
        const i = stripKeys.indexOf(mode) + step
        if (i >= 0 && i < stripKeys.length) setMode(stripKeys[i])
    }

    // The focus brackets and brightness, shown after a tap or a drag and
    // gone again after a few seconds.
    property bool reticleShown: false
    function showReticle() {
        if (!reticleShown) reticleIn.restart()
        reticleShown = true
        reticleHide.restart()
    }
    function focusAt(x, y) {
        ev = 0
        reticle.x = Math.max(0, Math.min(viewfinderArea.width - reticle.width - Theme.u(30), x - reticle.width / 2))
        reticle.y = Math.max(Theme.u(8), Math.min(viewfinderArea.height - reticle.height, y - reticle.height / 2))
        reticleShown = false
        showReticle()
        if (camera.isFocusModeSupported(Camera.FocusModeAuto)) {
            camera.customFocusPoint = Qt.point(x / viewfinderArea.width, y / viewfinderArea.height)
        }
    }

    property string proParam: ""
    property int proIso: 0
    property int proShutter: 0
    readonly property var proParams: [
        { key: "iso", title: qsTr("ISO"), works: lc },
        { key: "ss", title: qsTr("Shutter"), works: lc },
        { key: "wb", title: qsTr("WB"), works: false },
        { key: "fo", title: qsTr("Focus"), works: false },
        { key: "ev", title: qsTr("EV"), works: canAdjustExposure }
    ]
    readonly property var isoSteps: [0, 50, 64, 100, 200, 400, 800, 1600, 3200]
    readonly property var shutterSteps: [0, 500, 1000, 2000, 4000, 8333, 16667, 33333, 66667]
    readonly property var evSteps: [-1, -0.7, -0.3, 0, 0.3, 0.7, 1]
    function shutterText(us) { return us >= 1000000 ? (us / 1000000).toFixed(1) + " s" : "1/" + Math.round(1000000 / us) }
    function proValues(key) {
        if (key === "iso") return isoSteps.map(v => ({ label: v === 0 ? qsTr("Auto") : v + " ISO" }))
        if (key === "ss") return shutterSteps.map(v => ({ label: v === 0 ? qsTr("Auto") : shutterText(v) + " s" }))
        if (key === "ev") return evSteps.map(v => ({ label: (v > 0 ? "+" : v < 0 ? "\u2212" : "") + Math.abs(v).toFixed(1) }))
        return []
    }
    function proIndex(key) {
        if (key === "iso") return proIso
        if (key === "ss") return proShutter
        if (key === "ev") {
            let best = 0
            for (let i = 0; i < evSteps.length; i++) if (Math.abs(evSteps[i] - ev) < Math.abs(evSteps[best] - ev)) best = i
            return best
        }
        return 0
    }
    function proLabel(key) {
        if (key === "iso") return proIso === 0 ? qsTr("Auto") : String(isoSteps[proIso])
        if (key === "ss") return proShutter === 0 ? qsTr("Auto") : shutterText(shutterSteps[proShutter])
        if (key === "wb") return qsTr("Auto")
        if (key === "fo") return qsTr("Fixed")
        return proValues("ev")[proIndex("ev")].label
    }
    function proStep(step) {
        if (proParam === "iso") proIso = Math.max(0, Math.min(isoSteps.length - 1, proIso + step))
        else if (proParam === "ss") proShutter = Math.max(0, Math.min(shutterSteps.length - 1, proShutter + step))
        else if (proParam === "ev") ev = evSteps[Math.max(0, Math.min(evSteps.length - 1, proIndex("ev") + step))]
    }
    Binding { target: Libcamera; property: "night"; value: page.mode === "Night"; when: page.lc }
    Binding { target: Libcamera; property: "manualIso"; value: page.mode === "Pro" ? page.isoSteps[page.proIso] : 0; when: page.lc }
    Binding { target: Libcamera; property: "manualExposureUs"; value: page.mode === "Pro" ? page.shutterSteps[page.proShutter] : 0; when: page.lc }

    // Under the viewfinder: what the camera is doing now.
    readonly property string readout: {
        if (mode === "Video") return videoLines + "p · 30 fps"
        if (!lc || Libcamera.exposureUs <= 0) return mode === "Night" ? qsTr("Night") : ""
        const parts = [shutterText(Libcamera.exposureUs), "ISO " + Libcamera.iso]
        if (mode === "Night") parts.unshift(qsTr("Night"))
        if (Math.abs(ev) > 0.05) parts.push((ev > 0 ? "+" : "\u2212") + Math.abs(ev).toFixed(1) + " EV")
        return parts.join(" · ")
    }

    Timer {
        id: countdownTimer
        interval: 1000
        repeat: true
        onTriggered: {
            page.countdown--
            if (page.countdown <= 0) {
                stop()
                page.capture()
            }
        }
    }
    Timer { id: flashOff; interval: 90; onTriggered: page.flashing = false }
    Timer { id: noteTimer; interval: 3200; onTriggered: page.note = "" }

    // Viewfinder (Camera board): 8 in from the sides, 96 from the top,
    // 374 by 498, 18 corners.
    Item {
        id: viewfinderArea
        x: Theme.u(8)
        y: page.by(96)
        width: parent.width - 2 * x
        height: Theme.u(498)
        clip: true
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: vfMask
        }

        Rectangle {
            anchors.fill: parent
            color: "#0b0c0f"
        }

        VideoOutput {
            id: viewfinder
            anchors.fill: parent
            fillMode: VideoOutput.PreserveAspectCrop
            visible: page.running
            // libcamera's zoom is digital: the viewfinder scales up here and
            // the photo is cropped to match.
            scale: page.lc ? page.zoom : 1
        }

        // The grid from settings: thirds by default, at 13% white.
        readonly property var gridLines: page.grid === "3x3" ? [1 / 3, 2 / 3]
            : page.grid === "4x4" ? [0.25, 0.5, 0.75]
            : page.grid === "golden" ? [0.382, 0.618] : []
        Repeater {
            model: viewfinderArea.gridLines
            Rectangle {
                required property real modelData
                x: Math.round(viewfinderArea.width * modelData) - 1
                width: 1
                height: viewfinderArea.height
                color: Qt.rgba(1, 1, 1, 0.13)
                visible: page.running
            }
        }
        Repeater {
            model: viewfinderArea.gridLines
            Rectangle {
                required property real modelData
                y: Math.round(viewfinderArea.height * modelData) - 1
                width: viewfinderArea.width
                height: 1
                color: Qt.rgba(1, 1, 1, 0.13)
                visible: page.running
            }
        }

        // The level marks either side of the middle.
        Row {
            anchors.centerIn: parent
            spacing: Theme.u(190)
            visible: page.running && page.mode !== "Pro"
            Repeater {
                model: 2
                Rectangle {
                    width: Theme.u(34)
                    height: Theme.u(1.5)
                    radius: height / 2
                    color: Qt.rgba(1, 1, 1, 0.5)
                }
            }
        }

        // Tap to focus and meter; drag up or down for brightness; pinch to
        // zoom; swipe sideways for the next or previous mode.
        PinchArea {
            anchors.fill: parent
            enabled: page.running
            property real startZoom: 1
            onPinchStarted: startZoom = page.zoom
            onPinchUpdated: (p) => { page.zoom = Math.max(page.zoomMin, Math.min(page.zoomMax, startZoom * p.scale)) }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                property point start
                property string gesture: ""
                property real startEv: 0
                onPressed: (m) => { start = Qt.point(m.x, m.y); gesture = ""; startEv = page.ev }
                onPositionChanged: (m) => {
                    const dx = m.x - start.x
                    const dy = m.y - start.y
                    if (gesture === "") {
                        if (Math.abs(dy) > Theme.u(16) && Math.abs(dy) > 1.5 * Math.abs(dx) && page.canAdjustExposure
                                && page.mode !== "Pro") {
                            gesture = "ev"
                            start = Qt.point(m.x, m.y)
                            page.showReticle()
                        } else if (Math.abs(dx) > Theme.u(16)) {
                            gesture = "swipe"
                        }
                    }
                    if (gesture === "ev") {
                        // 180 points of travel from -2 to +2, in thirds of a stop.
                        const v = Math.round(Math.max(-2, Math.min(2, startEv - dy / Theme.u(45))) * 3) / 3
                        page.ev = Math.abs(v) < 0.1 ? 0 : v
                        reticleHide.restart()
                    }
                }
                onReleased: (m) => {
                    const dx = m.x - start.x
                    const dy = m.y - start.y
                    if (gesture === "swipe" && Math.abs(dx) > Theme.u(50) && Math.abs(dx) > 1.5 * Math.abs(dy)) {
                        page.stepMode(dx < 0 ? 1 : -1)
                    } else if (gesture === "") {
                        page.focusAt(m.x, m.y)
                    }
                }
            }
        }

        // Focus: four corner brackets round a diamond in the accent, and the
        // brightness beside them; a tap puts it there, a drag moves the mark.
        Item {
            id: reticle
            x: Theme.u(160) - Theme.u(8)
            y: Theme.u(262) - Theme.u(96)
            width: Theme.u(76)
            height: Theme.u(76)
            visible: page.running && page.mode !== "Pro" && opacity > 0
            opacity: page.reticleShown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.ms(300) } }

            Repeater {
                model: [[0, 0], [1, 0], [0, 1], [1, 1]]
                Item {
                    required property var modelData
                    x: modelData[0] ? reticle.width - width : 0
                    y: modelData[1] ? reticle.height - height : 0
                    width: Theme.u(14)
                    height: Theme.u(14)
                    clip: true
                    Rectangle {
                        x: modelData[0] ? -width + parent.width : 0
                        y: modelData[1] ? -height + parent.height : 0
                        width: parent.width * 2
                        height: parent.height * 2
                        radius: Theme.u(6)
                        color: "transparent"
                        border.color: "#ffffff"
                        border.width: Theme.u(1.5)
                    }
                }
            }
            Rectangle {
                anchors.centerIn: parent
                width: Theme.u(6)
                height: width
                radius: Theme.u(1)
                rotation: 45
                color: Theme.accent
            }
            // Brightness: the sun over a track, the mark at the value.
            Item {
                x: Theme.u(92)
                y: -Theme.u(8)
                width: Theme.u(16)
                height: Theme.u(92)
                visible: page.canAdjustExposure
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "sun"
                    size: 14
                    color: "#ffffff"
                }
                Rectangle {
                    id: evTrack
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Theme.u(18)
                    width: Theme.u(1.5)
                    height: parent.height - y
                    radius: width / 2
                    color: Qt.rgba(1, 1, 1, 0.45)
                    Rectangle {
                        x: -Theme.u(4)
                        y: (2 - page.ev) / 4 * evTrack.height - height / 2
                        width: Theme.u(9.5)
                        height: Theme.u(1.5)
                        radius: height / 2
                        color: "#ffffff"
                    }
                }
                Label {
                    anchors.left: parent.right
                    anchors.leftMargin: Theme.u(4)
                    y: Theme.u(18) + (2 - page.ev) / 4 * evTrack.height - height / 2
                    visible: Math.abs(page.ev) > 0.05
                    text: (page.ev > 0 ? "+" : "−") + Math.abs(page.ev).toFixed(1)
                    size: 12
                    weight: 600
                    color: "#ffffff"
                }
            }
            // m-reticle: in from 1.25 with a small overshoot.
            NumberAnimation {
                id: reticleIn
                target: reticle
                property: "scale"
                from: 1.25
                to: 1
                duration: Theme.ms(500)
                easing.type: Easing.OutBack
            }
        }
        Timer {
            id: reticleHide
            interval: 3500
            onTriggered: page.reticleShown = false
        }

        // Night and Portrait say what they are doing, top left.
        Rectangle {
            x: Theme.u(12)
            y: Theme.u(12)
            visible: page.running && (page.mode === "Night" || page.mode === "Portrait") && !page.recording
            height: Theme.u(30)
            width: badgeRow.width + Theme.u(20)
            radius: Theme.u(9)
            color: Qt.rgba(12 / 255, 14 / 255, 18 / 255, 0.6)
            Row {
                id: badgeRow
                anchors.centerIn: parent
                spacing: Theme.u(6)
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    path: page.mode === "Night" ? "M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z" : Icons.person
                    size: 15
                    color: "#ffffff"
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.mode === "Night" ? qsTr("Up to 1/4 s, 10 frames") : qsTr("2×, no background blur yet")
                    size: 13
                    weight: 600
                }
            }
        }

        // Recording: a red pill with the time, top centre.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(12)
            visible: page.recording
            height: Theme.u(30)
            width: recRow.width + Theme.u(24)
            radius: Theme.u(9)
            color: "#e5484d"
            Row {
                id: recRow
                anchors.centerIn: parent
                spacing: Theme.u(7)
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(7)
                    height: width
                    radius: Theme.u(2)
                    color: "#ffffff"
                    SequentialAnimation on opacity {
                        running: page.recording && !page.recordPaused
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.25; duration: 500 }
                        NumberAnimation { to: 1; duration: 500 }
                    }
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Math.floor(page.recordedMs / 60000) + ":" + String(Math.floor(page.recordedMs / 1000) % 60).padStart(2, "0")
                          + (Backend.microphoneAllowed ? "" : qsTr(", no sound"))
                    size: 14
                    weight: 600
                    font.features: { "tnum": 1 }
                }
            }
        }

        // A short message (copied, a mode that cannot do something), on the
        // viewfinder where it never covers a control.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(52)
            visible: opacity > 0
            opacity: page.note.length > 0 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            height: Theme.u(30)
            width: Math.min(parent.width - Theme.u(24), noteLabel.implicitWidth + Theme.u(24))
            radius: Theme.u(9)
            color: Qt.rgba(12 / 255, 14 / 255, 18 / 255, 0.7)
            Label {
                id: noteLabel
                anchors.centerIn: parent
                width: parent.width - Theme.u(24)
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: page.note
                size: 13
                weight: 600
            }
        }

        // Shutter flash: white at 85% for 40 ms, out over 420 ms.
        Rectangle {
            anchors.fill: parent
            color: "#ffffff"
            opacity: page.flashing ? 0.85 : 0
            Behavior on opacity { NumberAnimation { duration: page.flashing ? 40 : Theme.ms(420); easing.type: Easing.OutQuad } }
        }

        Label {
            anchors.centerIn: parent
            visible: page.countdown > 0
            text: page.countdown
            size: 120
            weight: 200
            color: "#ffffff"
            font.features: { "tnum": 1 }
        }

        // Lenses, in a pill at the foot of the viewfinder: only the steps
        // the camera can do; the current one white with its zoom.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(14)
            visible: page.running && !(page.mode === "Pro" && page.proParam !== "") && lensRow.children.length > 1
            height: Theme.u(40)
            width: lensRow.width + Theme.u(8)
            radius: Theme.u(12)
            color: Qt.rgba(12 / 255, 14 / 255, 18 / 255, 0.6)
            Row {
                id: lensRow
                anchors.centerIn: parent
                spacing: Theme.u(2)
                Repeater {
                    id: zoomSteps
                    model: [0.5, 1, 2, 5].filter(z => z >= page.zoomMin - 0.01 && z <= page.zoomMax + 0.01)
                    delegate: Rectangle {
                        id: step
                        required property real modelData
                        required property int index
                        readonly property real next: index + 1 < zoomSteps.count ? zoomSteps.model[index + 1] : 1e9
                        readonly property bool current: page.zoom > modelData - 0.05 && page.zoom < next - 0.05
                        height: Theme.u(32)
                        width: Math.max(Theme.u(38), stepLabel.implicitWidth + Theme.u(16))
                        radius: Theme.u(8)
                        color: current ? "#ffffff" : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.ms(200) } }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("%1 zoom").arg(modelData)
                        Label {
                            id: stepLabel
                            anchors.centerIn: parent
                            text: step.current ? (Math.round(page.zoom * 10) / 10) + "×"
                                : step.modelData === 0.5 ? "0.5" : String(step.modelData)
                            size: 13
                            weight: 600
                            color: step.current ? "#13161b" : "#ffffff"
                            font.features: { "tnum": 1 }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.zoom = step.modelData
                        }
                    }
                }
            }
        }

        // Pro: the chosen setting on a ruler at the foot of the viewfinder,
        // with a step either way.
        Rectangle {
            id: ruler
            x: Theme.u(10)
            width: parent.width - 2 * x
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(10)
            height: Theme.u(64)
            radius: Theme.u(14)
            color: Qt.rgba(12 / 255, 14 / 255, 18 / 255, 0.7)
            visible: page.mode === "Pro" && page.proParam !== ""
            readonly property var values: page.proValues(page.proParam)
            readonly property int at: page.proIndex(page.proParam)

            component Step: Rectangle {
                property string glyph
                signal stepped()
                width: Theme.u(40)
                height: Theme.u(40)
                radius: Theme.u(10)
                color: Qt.rgba(1, 1, 1, 0.1)
                Icon {
                    anchors.centerIn: parent
                    path: parent.glyph
                    size: 18
                    color: "#ffffff"
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: parent.stepped()
                }
            }
            Step {
                x: Theme.u(6)
                anchors.verticalCenter: parent.verticalCenter
                glyph: "M5 12h14"
                Accessible.name: qsTr("Decrease")
                onStepped: page.proStep(-1)
            }
            Item {
                x: Theme.u(52)
                width: parent.width - 2 * x
                height: parent.height
                clip: true
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Theme.u(8)
                    text: ruler.values.length > 0 ? ruler.values[ruler.at].label : ""
                    size: 15
                    weight: 600
                    font.features: { "tnum": 1 }
                }
                Repeater {
                    model: ruler.values.length * 5
                    Rectangle {
                        required property int index
                        readonly property bool major: index % 5 === 0
                        x: parent.width / 2 + (index - ruler.at * 5) * Theme.u(8)
                        Behavior on x { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                        y: Theme.u(major ? 36 : 40)
                        width: 1
                        height: Theme.u(major ? 14 : 6)
                        color: Qt.rgba(1, 1, 1, major ? 0.7 : 0.3)
                    }
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Theme.u(32)
                    width: Theme.u(7)
                    height: width
                    radius: Theme.u(1)
                    rotation: 45
                    color: Theme.accent
                }
            }
            Step {
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(6)
                anchors.verticalCenter: parent.verticalCenter
                glyph: "M5 12h14M12 5v14"
                Accessible.name: qsTr("Increase")
                onStepped: page.proStep(1)
            }
        }

        // Honest states: no camera, camera switched off, or a failure.
        Column {
            id: absent
            anchors.centerIn: parent
            width: parent.width - Theme.u(64)
            spacing: Theme.u(8)
            visible: !page.running
            // Off first: with the switch off the cameras are not even visible.
            readonly property string state: !page.allowed ? "off" : !page.hasCamera ? "none" : page.cameraError !== "" ? "error" : "starting"

            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: absent.state !== "starting"
                path: Icons.camera + "M2 2l20 20"
                size: 40
                color: Theme.textSecondary
            }
            Item { width: 1; height: Theme.u(6); visible: absent.state !== "starting" }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: absent.state !== "starting"
                text: absent.state === "none" ? qsTr("No camera found")
                    : absent.state === "off" ? qsTr("Camera is off")
                    : qsTr("The camera could not start")
                size: 20
                weight: 600
            }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                visible: absent.state !== "starting"
                text: absent.state === "none" ? qsTr("This phone has no camera that Wild OS can use.")
                    : absent.state === "off" ? (Backend.secure ? qsTr("Camera access is off for every app. Unlock the phone to turn it on.")
                                                               : qsTr("Camera access is off for every app. Turn it on here or in quick controls."))
                    : page.cameraError
                size: 15
                color: Theme.textSecondary
            }
            Item { width: 1; height: Theme.u(10); visible: absent.state === "off" }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: absent.state === "off" && !Backend.secure
                text: qsTr("Turn on camera")
                size: "small"
                onClicked: Backend.allowCamera()
            }
        }

        // A code found in Photo with Smart Content Detection.
        Rectangle {
            visible: page.running && page.mode === "Photo" && page.smartDetection && scanner.text.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height - height - Theme.u(64)
            width: parent.width - Theme.u(24)
            height: scanColumn.height + Theme.u(28)
            radius: Theme.u(18)
            color: Qt.rgba(0, 0, 0, 0.6)

            Column {
                id: scanColumn
                x: Theme.u(16)
                y: Theme.u(14)
                width: parent.width - 2 * x
                spacing: Theme.u(10)
                Label {
                    width: parent.width
                    text: scanner.text
                    size: 15
                    weight: 500
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Row {
                    spacing: Theme.u(10)
                    Button {
                        text: qsTr("Copy")
                        style: "secondary"
                        size: "small"
                        onClicked: { Backend.copyText(scanner.text); page.showNote(qsTr("Copied")) }
                    }
                    Button {
                        visible: scanner.isLink && !Backend.secure
                        text: qsTr("Open")
                        size: "small"
                        onClicked: Backend.openLink(scanner.text)
                    }
                }
            }
        }
    }
    Rectangle {
        id: vfMask
        visible: false
        layer.enabled: true
        width: viewfinderArea.width
        height: viewfinderArea.height
        radius: Theme.u(18)
    }

    // Top chips (Camera board, top 48): flash and timer on the left; the
    // video size or JPG, and settings on the right. 36 high, 10 corners,
    // #16181d, the accent's tint when on.
    component Chip: Rectangle {
        id: chip
        property string glyph
        property string text
        property bool on: false
        property color glyphColor: "#ffffff"
        signal clicked()
        height: Theme.u(36)
        width: Math.max(Theme.u(36), chipRow.width + Theme.u(18))
        radius: Theme.u(10)
        color: on ? Qt.rgba(143 / 255, 180 / 255, 255 / 255, 0.24) : "#16181d"
        opacity: enabled ? 1 : 0.4
        scale: chipArea.pressed ? Theme.pressScale : 1
        Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
        Accessible.role: Accessible.Button
        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: Theme.u(5)
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: chip.glyph !== ""
                path: chip.glyph
                size: 22
                color: chip.on ? "#e3ebff" : chip.glyphColor
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: chip.text !== ""
                text: chip.text
                size: 13
                weight: 600
                tracking: 0.02
                color: chip.on ? "#e3ebff" : "#ffffff"
            }
        }
        MouseArea {
            id: chipArea
            anchors.fill: parent
            onClicked: chip.clicked()
        }
    }
    Row {
        x: Theme.u(12)
        y: page.by(48) + Theme.u(2)
        spacing: Theme.u(6)
        Chip {
            enabled: page.running && (page.lc ? Libcamera.hasFlash : camera.isFlashModeSupported(Camera.FlashOn))
            glyph: "M13 2L4 14h7l-1 8 9-12h-7z"
            glyphColor: page.flash === "on" ? Theme.accent : "#ffffff"
            text: page.flash === "auto" ? "A" : ""
            Accessible.name: page.flash === "off" ? qsTr("Flash off") : page.flash === "on" ? qsTr("Flash on") : qsTr("Flash auto")
            // Off, auto, on, as the board cycles them.
            onClicked: page.setSetting("flash", page.flash === "off" ? "auto" : page.flash === "auto" ? "on" : "off")
        }
        Chip {
            visible: page.mode !== "Video"
            enabled: page.running
            glyph: Icons.timer
            on: page.timerSeconds > 0
            text: page.timerSeconds > 0 ? page.timerSeconds + "s" : ""
            Accessible.name: page.timerSeconds > 0 ? qsTr("Timer %1 seconds").arg(page.timerSeconds) : qsTr("Timer off")
            onClicked: page.timerSeconds = page.timerSeconds === 0 ? 3 : page.timerSeconds === 3 ? 10 : 0
        }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        y: page.by(48) + Theme.u(2)
        spacing: Theme.u(6)
        Chip {
            visible: page.mode === "Video"
            enabled: page.running && !page.recording
            text: page.videoLines + "p"
            Accessible.name: qsTr("Video size %1p").arg(page.videoLines)
            onClicked: page.setSetting("videoLines", page.videoLines === 1080 ? 720 : 1080)
        }
        Chip {
            visible: page.mode !== "Video"
            enabled: false
            text: "JPG"
            Accessible.name: qsTr("Format JPG")
        }
        Chip {
            // Over the lock screen nothing changes the phone's settings.
            visible: !Backend.secure
            glyph: "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5"
            Accessible.name: qsTr("Camera settings")
            onClicked: page.pageStack.push(settingsPage, { camera: page })
        }
    }

    // Under the viewfinder (top 602): what the camera is doing, or in Pro
    // its settings to pick.
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.by(602) + (Theme.u(42) - height) / 2
        visible: page.running && page.mode !== "Pro"
        text: page.readout
        size: 13
        weight: 500
        tracking: 0.04
        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
        font.features: { "tnum": 1 }
    }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.by(602)
        spacing: Theme.u(4)
        visible: page.running && page.mode === "Pro"
        Repeater {
            model: page.proParams
            delegate: Rectangle {
                id: param
                required property var modelData
                readonly property bool on: page.proParam === modelData.key
                readonly property bool works: modelData.works
                width: Math.max(Theme.u(62), paramCol.width + Theme.u(16))
                height: Theme.u(42)
                radius: Theme.u(10)
                color: on ? Qt.rgba(143 / 255, 180 / 255, 255 / 255, 0.24) : "#16181d"
                opacity: works ? 1 : 0.45
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title
                Column {
                    id: paramCol
                    anchors.centerIn: parent
                    spacing: Theme.u(1)
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: param.modelData.title.toUpperCase()
                        size: 10
                        weight: 600
                        tracking: 0.08
                        opacity: 0.6
                        color: param.on ? "#e3ebff" : "#ffffff"
                    }
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: page.proLabel(param.modelData.key)
                        size: 14
                        weight: 600
                        color: param.on ? "#e3ebff" : "#ffffff"
                        font.features: { "tnum": 1 }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: param.works
                    onClicked: page.proParam = param.on ? "" : param.modelData.key
                }
            }
        }
    }

    // Modes (top 650): a strip that slides so the current one sits in the
    // middle, over ticks that slide with it, and the accent's diamond.
    Item {
        id: modeStrip
        y: page.by(650)
        width: parent.width
        height: Theme.u(52)
        clip: true
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: stripMask
        }
        readonly property real cell: Theme.u(92)
        readonly property int at: page.stripKeys.indexOf(page.mode)

        Row {
            x: modeStrip.width / 2 - (modeStrip.at + 0.5) * modeStrip.cell
            Behavior on x { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
            Repeater {
                model: page.stripKeys
                delegate: Item {
                    id: modeCell
                    required property string modelData
                    readonly property bool current: page.mode === modelData
                    width: modeStrip.cell
                    height: Theme.u(36)
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: page.modeTitles[modelData]
                    Accessible.checked: current
                    Label {
                        anchors.centerIn: parent
                        text: page.modeTitles[modeCell.modelData]
                        size: 15
                        weight: modeCell.current ? 600 : 500
                        tracking: 0.01
                        color: modeCell.current ? "#ffffff" : Qt.rgba(1, 1, 1, 0.45)
                        Behavior on color { ColorAnimation { duration: Theme.ms(250) } }
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: !page.recording
                        onClicked: page.setMode(modeCell.modelData)
                    }
                }
            }
        }
        Item {
            y: parent.height - Theme.u(14)
            x: -modeStrip.at * Theme.u(30) - Theme.u(120)
            Behavior on x { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
            Repeater {
                model: 107
                Rectangle {
                    required property int index
                    readonly property bool major: index % 5 === 0
                    x: index * Theme.u(6)
                    y: Theme.u(major ? 0 : 5)
                    width: 1
                    height: Theme.u(major ? 10 : 5)
                    color: Qt.rgba(1, 1, 1, major ? 0.45 : 0.22)
                }
            }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(1)
            width: Theme.u(6)
            height: width
            radius: Theme.u(1)
            rotation: 45
            color: Theme.accent
        }
    }
    // The strip fades out at both ends.
    Rectangle {
        id: stripMask
        visible: false
        layer.enabled: true
        width: modeStrip.width
        height: modeStrip.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.25; color: "black" }
            GradientStop { position: 0.75; color: "black" }
            GradientStop { position: 1; color: "transparent" }
        }
    }

    // Last photo, shutter, switch camera (top 716, 34 from the sides).
    Item {
        y: page.by(716)
        x: Theme.u(34)
        width: parent.width - 2 * x
        height: Theme.u(78)

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            visible: page.recording
            width: Theme.u(52)
            height: width
            radius: Theme.u(14)
            color: "#16181d"
            Accessible.role: Accessible.Button
            Accessible.name: page.recordPaused ? qsTr("Resume recording") : qsTr("Pause recording")
            Icon {
                anchors.centerIn: parent
                path: page.recordPaused ? "M8 5l11 7-11 7z" : "M9 5v14M15 5v14"
                size: 24
            }
            MouseArea {
                anchors.fill: parent
                onClicked: page.togglePause()
            }
        }

        Rectangle {
            id: lastPhoto
            visible: !page.recording
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(52)
            height: width
            radius: Theme.u(14)
            color: "#16181d"
            clip: true
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Last photo")
            RoundedImage {
                anchors.fill: parent
                radius: Theme.u(14)
                readonly property string shown: Backend.thumbnail(Backend.lastCapture)
                visible: shown.length > 0
                source: shown.length > 0 ? "file://" + shown.split("/").map(encodeURIComponent).join("/") : ""
                sourceSize: Qt.size(160, 160)
                // m-thumb: in from small with a little overshoot after a shot.
                scale: page.flashing ? 0.4 : 1
                Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
            }
            MouseArea {
                anchors.fill: parent
                enabled: Backend.lastCapture.length > 0
                onClicked: Backend.secure ? sessionViewer.open() : Backend.openInPhotos(Backend.lastCapture)
            }
        }

        Item {
            id: shutter
            anchors.centerIn: parent
            width: Theme.u(78)
            height: width
            opacity: page.canShoot || page.recording || (page.mode === "Video" && page.running) ? 1 : 0.4
            Accessible.role: Accessible.Button
            Accessible.name: page.mode === "Video" ? (page.recording ? qsTr("Stop recording") : qsTr("Start recording")) : qsTr("Take photo")

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "transparent"
                border.color: "#ffffff"
                border.width: Theme.u(3)
            }
            Rectangle {
                anchors.centerIn: parent
                width: page.recording ? Theme.u(28) : Theme.u(62)
                height: width
                radius: page.recording ? Theme.u(7) : width / 2
                color: page.mode === "Video" ? "#e5484d" : "#ffffff"
                scale: shutterArea.pressed ? 0.9 : 1
                Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                Behavior on radius { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                Behavior on color { ColorAnimation { duration: Theme.ms(250) } }
                Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
            }
            MouseArea {
                id: shutterArea
                anchors.fill: parent
                onClicked: page.shoot()
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: page.recording
            width: Theme.u(52)
            height: width
            radius: Theme.u(14)
            color: "#16181d"
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Take a photo")
            Rectangle {
                anchors.centerIn: parent
                width: Theme.u(28)
                height: width
                radius: width / 2
                color: "#ffffff"
                scale: snapArea.pressed ? 0.88 : 1
                Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
            }
            MouseArea {
                id: snapArea
                anchors.fill: parent
                onClicked: page.capture()
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: !page.recording
            width: Theme.u(52)
            height: width
            radius: Theme.u(14)
            color: "#16181d"
            opacity: page.cameraCount > 1 ? 1 : 0.4
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Switch camera")
            Icon {
                anchors.centerIn: parent
                path: "M20 11a8 8 0 0 0-14.3-4.9L4 8M4 3v5h5M4 13a8 8 0 0 0 14.3 4.9L20 16M20 21v-5h-5"
                size: 24
            }
            MouseArea {
                anchors.fill: parent
                enabled: page.cameraCount > 1 && !page.recording
                onClicked: {
                    page.deviceIndex = (page.deviceIndex + 1) % page.cameraCount
                    page.zoom = 1
                }
            }
        }
    }

    Component {
        id: settingsPage
        CameraSettings {}
    }

    // Over the lock screen the last photo opens these, never Photos.
    SessionViewer {
        id: sessionViewer
        anchors.fill: parent
    }
}
