import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import Wild.Ui
import WildSettings.Backend

// Adding a fingerprint ("Fingerprint setup" board): a word on what it is,
// then the touches, then a name. The drawing's ridges fill with the accent
// one touch at a time and the ring counts round, as on iOS; the sensor's
// spot sits where the panel's sensor really is, as on a Pixel. The
// progress is the sensor's own count of touches still wanted, which on the
// Pixel 6 is about 40, not a fixed number of stages. The first 8 of the
// board's 14 ridges are the centre of the finger, the rest its edges.
Page {
    id: page
    objectName: "fingerprint-setup"
    title: qsTr("Add a fingerprint")
    headerStyle: "none"

    // The PIN is asked for here first; Fingerprint settings asks it itself.
    property bool needPin: false
    // intro, enrol, done, failed
    property string step: "intro"
    property string finger: ""
    property string issue: ""
    property int issuesInRow: 0
    property string failure: ""
    readonly property int ridges: 14
    readonly property real progress: Fingerprint.progress
    readonly property bool edges: progress >= 8 / ridges

    function begin() {
        issue = ""
        issuesInRow = 0
        failure = ""
        step = "enrol"
        Fingerprint.enroll()
    }
    function saveName() {
        const n = nameField.text.trim()
        if (finger !== "" && n.length > 0 && n !== Fingerprint.name(finger)) Fingerprint.rename(finger, n)
    }
    function leave() {
        if (Fingerprint.enrolling) Fingerprint.cancel()
        page.back()
    }
    Component.onDestruction: if (Fingerprint.enrolling) Fingerprint.cancel()

    Connections {
        target: Fingerprint
        function onEnrollStatus(what) {
            if (page.step !== "enrol") return
            if (what === "passed") {
                page.issue = ""
                page.issuesInRow = 0
                Fingerprint.haptic("toggle")
                pop.restart()
            } else {
                page.issue = what
                page.issuesInRow += 1
                Fingerprint.haptic("error")
                shake.restart()
            }
        }
        function onEnrollFinished(ok, why, finger) {
            if (page.step !== "enrol") return
            if (ok) {
                page.finger = finger
                nameField.text = Fingerprint.name(finger)
                Fingerprint.haptic("success")
                page.step = "done"
            } else {
                Fingerprint.haptic("error")
                page.failure = why
                page.step = "failed"
            }
        }
    }

    // The board's two buttons: white, and plain or outlined.
    component BoardButton: Rectangle {
        id: bb
        property string text
        property string kind: "white" // white, plain, outline
        signal clicked()
        width: parent ? parent.width : 0
        height: Theme.u(52)
        radius: Theme.u(16)
        color: kind === "white" ? "#ffffff" : "transparent"
        border.width: kind === "outline" ? 1 : 0
        border.color: "#2f3033"
        Accessible.role: Accessible.Button
        Accessible.name: text
        Label {
            anchors.centerIn: parent
            text: bb.text
            size: 16
            weight: 600
            color: bb.kind === "white" ? "#141618" : "#ffffff"
        }
        Pressable { anchors.fill: parent; radius: bb.radius; onClicked: bb.clicked() }
    }

    // The brand gradient over the print's 48 unit grid, top to bottom, as
    // the Fingerprint setup board fills it.
    component Brand: LinearGradient {
        x1: 0; y1: 5; x2: 0; y2: 44
        GradientStop { position: 0; color: "#b4caff" }
        GradientStop { position: 0.5; color: "#7d97ec" }
        GradientStop { position: 1; color: "#f0a3ae" }
    }

    // The accent as a shape fill: one stop, so it draws flat.
    component Accent: LinearGradient {
        property real span: 48
        x1: 0; y1: 0; x2: span; y2: span
        GradientStop { position: 0; color: Theme.accent }
    }

    overlay: [
        Rectangle { anchors.fill: parent; color: "#0d0e11" },

        // A word on what it is.
        Item {
            anchors.fill: parent
            visible: page.step === "intro"
            Column {
                x: Theme.u(28)
                y: Theme.u(64)
                width: parent.width - 2 * x
                Item {
                    x: -Theme.u(10)
                    width: Theme.u(44); height: width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Back")
                    Icon { anchors.centerIn: parent; name: "back"; size: 22; strokeWidth: 1.8 }
                    Pressable { anchors.fill: parent; radius: Theme.u(12); onClicked: page.leave() }
                }
                Item { width: 1; height: Theme.u(18) }
                // The phone, with the print pulsing where its sensor really
                // is (Fingerprint setup board: 168 by 300, 30 corners).
                Rectangle {
                    id: phone
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.u(168)
                    height: Theme.u(300)
                    radius: Theme.u(30)
                    color: "#121419"
                    border.width: Math.max(1, Theme.u(1.5))
                    border.color: Qt.rgba(1, 1, 1, 0.2)
                    // Where the sensor's centre is, as a share of the
                    // screen's height; the board's place if the bridge has
                    // not said.
                    readonly property real sensorShare: spot.known && page.Window.window
                        ? Fingerprint.sensorY * spot.scale / page.Window.window.height : 238 / 300
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(10)
                        width: Theme.u(10); height: width; radius: width / 2
                        color: Qt.rgba(1, 1, 1, 0.14)
                    }
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(34)
                        text: Qt.formatTime(new Date(), "hh:mm")
                        size: 30
                        weight: 300
                        color: Qt.rgba(1, 1, 1, 0.35)
                    }
                    Item {
                        id: phonePrint
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: phone.height * phone.sensorShare - height / 2
                        width: Theme.u(52)
                        height: width
                        // The pulse: a ring of the accent growing out and
                        // fading, every 1.8 s.
                        Rectangle {
                            id: pulse
                            anchors.centerIn: parent
                            property real grow: 0
                            width: Theme.u(64) + 2 * grow
                            height: width
                            radius: width / 2
                            color: "transparent"
                            border.width: grow
                            border.color: Qt.rgba(143 / 255, 170 / 255, 1, 0.45 * (1 - grow / Theme.u(22)))
                            NumberAnimation on grow {
                                running: page.step === "intro" && !Theme.reducedMotion
                                loops: Animation.Infinite
                                from: 0
                                to: Theme.u(22)
                                duration: 1800
                                easing.type: Easing.OutCubic
                            }
                        }
                        FingerprintMark {
                            anchors.fill: parent
                            size: parent.width
                            gradient: Brand {}
                        }
                    }
                }
                Item { width: 1; height: Theme.u(6) }
                Label { topPadding: Theme.u(24); text: qsTr("Fingerprint"); size: 28; weight: 600 }
                Label {
                    topPadding: Theme.u(12)
                    width: parent.width
                    text: qsTr("Unlock with a touch.")
                    size: 16
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.75)
                    wrapMode: Text.WordWrap
                }
            }
            Column {
                x: Theme.u(28)
                width: parent.width - 2 * x
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(34)
                spacing: Theme.u(10)
                BoardButton { objectName: "fingerprint-continue"; text: qsTr("Continue"); onClicked: page.begin() }
                BoardButton { text: qsTr("Not now"); kind: "plain"; onClicked: page.leave() }
            }
        },

        // The touches.
        Item {
            id: enrolView
            anchors.fill: parent
            visible: page.step === "enrol"

            Item {
                x: Theme.u(28)
                y: Theme.u(64)
                width: parent.width - 2 * x
                height: Theme.u(44)
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Cancel")
                    size: 15
                    weight: 600
                    Pressable { anchors.fill: parent; anchors.margins: -Theme.u(8); onClicked: page.leave() }
                }
                Label {
                    objectName: "fingerprint-percent"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: Math.round(page.progress * 100) + "%"
                    size: 14
                    weight: 600
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.7)
                }
            }

            Item {
                id: print
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.u(64 + 44 + 22)
                width: Theme.u(220)
                height: width
                transform: Translate { id: shakeX }
                Accessible.role: Accessible.Indicator
                Accessible.name: qsTr("%1% of your fingerprint added").arg(Math.round(page.progress * 100))

                // The ring: its track, and the part done as a filled band
                // with round ends, so it can carry the gradient.
                readonly property real ringR: width / 2 - Theme.u(6)
                readonly property real band: Theme.u(4)
                function arc(p) {
                    const c = width / 2, ro = ringR + band / 2, ri = ringR - band / 2, cap = band / 2
                    const a = Math.min(p, 0.9999) * 2 * Math.PI
                    const big = a > Math.PI ? 1 : 0
                    const pt = (r, t) => (c + r * Math.sin(t)) + " " + (c - r * Math.cos(t))
                    return "M " + pt(ro, 0) + " A " + ro + " " + ro + " 0 " + big + " 1 " + pt(ro, a)
                         + " A " + cap + " " + cap + " 0 0 1 " + pt(ri, a)
                         + " A " + ri + " " + ri + " 0 " + big + " 0 " + pt(ri, 0)
                         + " A " + cap + " " + cap + " 0 0 1 " + pt(ro, 0) + " Z"
                }
                Shape {
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: Qt.rgba(1, 1, 1, 0.08)
                        strokeWidth: print.band
                        PathAngleArc {
                            centerX: print.width / 2; centerY: print.height / 2
                            radiusX: print.ringR; radiusY: print.ringR
                            startAngle: 0; sweepAngle: 360
                        }
                    }
                }
                Shape {
                    anchors.fill: parent
                    visible: ringShown.value > 0.002
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        strokeColor: "transparent"
                        fillGradient: Accent { span: print.width }
                        PathSvg { path: print.arc(ringShown.value) }
                    }
                }
                // Each step eases in, as the board's 350 ms transition does.
                QtObject {
                    id: ringShown
                    property real value: page.progress
                    Behavior on value { NumberAnimation { duration: 350; easing.type: Easing.OutCubic } }
                }

                Item {
                    id: drawing
                    anchors.centerIn: parent
                    width: Theme.u(150)
                    height: width
                    FingerprintMark { anchors.fill: parent; size: parent.width; color: Qt.rgba(1, 1, 1, 0.22) }
                    // The ridges done: the gradient drawing, shown from the
                    // bottom up to the share of the 14 ridges filled.
                    Item {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: parent.height * Math.round(ringShown.value * page.ridges) / page.ridges
                        clip: true
                        Behavior on height { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                        FingerprintMark {
                            anchors.bottom: parent.bottom
                            size: drawing.width
                            gradient: Brand {}
                        }
                    }
                }
            }
            SequentialAnimation {
                id: pop
                NumberAnimation { target: print; property: "scale"; to: 1.05; duration: 120; easing.type: Easing.OutQuad }
                NumberAnimation { target: print; property: "scale"; to: 1; duration: 180; easing.type: Easing.InOutQuad }
            }
            SequentialAnimation {
                id: shake
                NumberAnimation { target: shakeX; property: "x"; to: -Theme.u(10); duration: 63 }
                NumberAnimation { target: shakeX; property: "x"; to: Theme.u(8); duration: 84 }
                NumberAnimation { target: shakeX; property: "x"; to: -Theme.u(5); duration: 84 }
                NumberAnimation { target: shakeX; property: "x"; to: Theme.u(3); duration: 84 }
                NumberAnimation { target: shakeX; property: "x"; to: 0; duration: 105 }
            }

            Column {
                x: Theme.u(28)
                width: parent.width - 2 * x
                anchors.top: print.bottom
                anchors.topMargin: Theme.u(22)
                Label {
                    objectName: "fingerprint-title"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: page.progress === 0 && page.issue === "" ? qsTr("Touch the sensor")
                        : page.edges ? qsTr("Now the edges")
                        : qsTr("Lift and touch again")
                    size: 28
                    weight: 600
                }
                Label {
                    width: parent.width
                    topPadding: Theme.u(10)
                    height: Theme.u(54)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    size: 16
                    color: page.issue !== "" ? "#ffcf7a" : Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.75)
                    text: page.issuesInRow >= 5 ? qsTr("Clean the screen and your finger, then try again.")
                        : page.issue === "short" ? qsTr("Hold a little longer.")
                        : page.issue === "centre" ? qsTr("Put your finger in the middle of the sensor.")
                        : page.issue !== "" ? qsTr("Lift your finger and touch again.")
                        : page.progress === 0 ? ""
                        : page.edges ? qsTr("Use the sides and the tip of your finger.")
                        : qsTr("Move your finger a little each time.")
                }
            }

            // The sensor, where the panel's sensor is (or where the board
            // puts it, if the bridge has not said). Hidden while a finger is
            // on it: the panel's own bright circle shows there then.
            Item {
                id: spot
                readonly property real scale: Fingerprint.panelWidth > 0 && page.Window.window
                                              ? page.Window.window.width / Fingerprint.panelWidth : 0
                readonly property bool known: scale > 0
                width: Theme.u(84)
                height: width
                x: known ? Fingerprint.sensorX * scale - width / 2 : (parent.width - width) / 2
                y: known ? Fingerprint.sensorY * scale - height / 2 : Theme.u(650)
                opacity: Fingerprint.finger ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: 150 } }
                Rectangle {
                    id: sensorPulse
                    anchors.centerIn: parent
                    width: parent.width + 2 * grow
                    height: width
                    radius: width / 2
                    color: "transparent"
                    border.width: Theme.u(3)
                    border.color: Qt.rgba(143 / 255, 170 / 255, 1, 0.45 * (1 - grow / Theme.u(22)))
                    property real grow: 0
                    NumberAnimation on grow {
                        from: 0; to: Theme.u(22); duration: 1440; loops: Animation.Infinite
                        running: enrolView.visible
                        easing.type: Easing.OutQuad
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: Qt.rgba(143 / 255, 170 / 255, 1, 0.12)
                    border.color: Qt.rgba(1, 1, 1, 0.18)
                    border.width: 1
                }
                FingerprintMark { anchors.centerIn: parent; size: Theme.u(40); color: "#c9d6ff" }
            }
            Label {
                anchors.horizontalCenter: spot.horizontalCenter
                y: spot.y + spot.height + Theme.u(14)
                text: qsTr("Sensor")
                size: 13
                color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.55)
            }
        },

        // Done, and a name.
        Item {
            anchors.fill: parent
            visible: page.step === "done"
            Column {
                x: Theme.u(28)
                y: Theme.u(64 + 78)
                width: parent.width - 2 * x
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.u(132)
                    height: width
                    FingerprintMark {
                        anchors.fill: parent
                        size: parent.width
                        gradient: Brand {}
                    }
                    Rectangle {
                        x: parent.width + Theme.u(6) - width
                        y: parent.height + Theme.u(2) - height
                        width: Theme.u(40)
                        height: width
                        radius: Theme.u(12)
                        color: Theme.accent
                        border.width: Theme.u(4)
                        border.color: "#0d0e11"
                        Icon { anchors.centerIn: parent; size: 20; strokeWidth: 2.4; color: "#13161b"; path: "M5 12.5l4.5 4.5L19 7.5" }
                    }
                }
                Label {
                    objectName: "fingerprint-added"
                    topPadding: Theme.u(28)
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Fingerprint added")
                    size: 28
                    weight: 600
                }
                Label {
                    topPadding: Theme.u(30)
                    bottomPadding: Theme.u(8)
                    text: qsTr("Name")
                    size: 13
                    weight: 600
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.7)
                }
                TextField {
                    id: nameField
                    objectName: "fingerprint-name"
                    width: parent.width
                    placeholder: qsTr("Name")
                    onAccepted: { page.saveName(); input.focus = false }
                }
            }
            Column {
                x: Theme.u(28)
                width: parent.width - 2 * x
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(34)
                spacing: Theme.u(10)
                BoardButton {
                    visible: Fingerprint.fingers.length < Fingerprint.maxFingers
                    text: qsTr("Add another finger")
                    kind: "outline"
                    onClicked: { page.saveName(); page.begin() }
                }
                BoardButton {
                    objectName: "fingerprint-done"
                    text: qsTr("Done")
                    onClicked: { page.saveName(); page.back() }
                }
            }
        },

        // It did not finish.
        Item {
            anchors.fill: parent
            visible: page.step === "failed"
            Column {
                x: Theme.u(28)
                y: Theme.u(64 + 78)
                width: parent.width - 2 * x
                spacing: Theme.u(12)
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: page.failure === "duplicate" ? qsTr("This finger is already added")
                        : page.failure === "full" ? qsTr("No room for another fingerprint")
                        : page.failure === "busy" ? qsTr("The sensor is busy")
                        : qsTr("Setup did not finish")
                    size: 28
                    weight: 600
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: page.failure === "duplicate" ? qsTr("Try a different finger.")
                        : page.failure === "full" ? qsTr("Delete one to add another.")
                        : qsTr("Nothing was saved. Try again.")
                    size: 16
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.75)
                    wrapMode: Text.WordWrap
                }
            }
            Column {
                x: Theme.u(28)
                width: parent.width - 2 * x
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(34)
                spacing: Theme.u(10)
                BoardButton { visible: page.failure !== "full"; text: qsTr("Try again"); onClicked: page.begin() }
                BoardButton { text: qsTr("Not now"); kind: "plain"; onClicked: page.leave() }
            }
        },

        // From the first-run welcome, which has not asked for the PIN.
        PinSheet {
            open: page.needPin
            reason: qsTr("Enter your PIN to add a fingerprint.")
            onUnlocked: page.needPin = false
            onClosed: if (page.needPin) page.leave()
        }
    ]
}
