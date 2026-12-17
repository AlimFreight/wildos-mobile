import QtQuick
import WildShell
import WildShell.Backend

// The approval sheet ("Phone · Approve request" board): the paired computer
// wants something only this phone can allow. Fingerprint approves, Deny
// refuses, and the request ends by itself when its time runs out. Shown
// over everything, the lock screen too, since the phone is the key: an
// approval never unlocks the phone. Without a fingerprint the PIN does.
Item {
    id: sheetRoot
    readonly property bool shown: Approvals.pending
    readonly property bool needed: shown || unmapTimer.running
    onShownChanged: {
        if (!shown) unmapTimer.restart()
        usePin = false
        pinPad.clear()
        notice = ""
        failures = 0
    }
    Timer { id: unmapTimer; interval: Theme.moveMs }

    readonly property bool fpReady: Fingerprint.available && Fingerprint.enrolled > 0 && failures < 5
    // The sensor in this item's coordinates (it covers the panel, as the
    // lock screen does): the target sits over it, wherever this phone has
    // it. Without a known position the target is centred at the bottom.
    readonly property real fpScale: Fingerprint.panelWidth > 0 ? width / Fingerprint.panelWidth : 0
    readonly property bool fpPlaced: Fingerprint.hasSensor && fpScale > 0 && height > width
    readonly property real fpX: Fingerprint.sensorX * fpScale
    readonly property real fpY: Fingerprint.sensorY * fpScale
    property bool usePin: false
    property int failures: 0
    property string notice: ""
    Timer { id: noticeTimer; interval: 1600; onTriggered: sheetRoot.notice = "" }
    function say(text) { notice = text; noticeTimer.restart() }

    readonly property bool fpWanted: shown && fpReady && !usePin && !Approvals.answering && Power.screenOn
    onFpWantedChanged: fpWanted ? Fingerprint.start() : Fingerprint.stop()
    Connections {
        target: Fingerprint
        function onMatched() {
            if (!sheetRoot.fpWanted) return
            Haptics.success()
            Approvals.approve()
        }
        function onNoMatch() {
            if (!sheetRoot.fpWanted) return
            sheetRoot.failures += 1
            Haptics.error()
            sheetRoot.say(sheetRoot.failures >= 5 ? "Use your PIN" : "Not recognised")
        }
        function onRetry(why) {
            if (sheetRoot.fpWanted) sheetRoot.say(why === "verify-swipe-too-short" ? "Hold a little longer" : "Try again")
        }
    }
    Connections {
        target: Auth
        function onVerified(ok) {
            if (!sheetRoot.usePin || !sheetRoot.shown) return
            if (ok) {
                Approvals.approve()
            } else {
                pinPad.shake()
                pinPad.clear()
                sheetRoot.say("Wrong PIN")
            }
        }
    }

    readonly property var facts: [
        { label: "Asked by", value: Approvals.source },
        { label: "Changes", value: Approvals.changes },
        { label: "Ends in", value: clock(Approvals.secondsLeft) }
    ].filter(r => r.value !== "")
    function clock(s) { return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0") }
    readonly property string kindTitle: Approvals.kind === "signin" ? "Sign in" : Approvals.kind === "unlock" ? "Unlock"
                                      : Approvals.kind === "ssh" ? "Use an SSH key" : "Make a change"

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.62)
        opacity: sheetRoot.shown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        TapHandler {}
    }

    Item {
        id: sheet
        objectName: "approve-sheet"
        x: Theme.u(8)
        width: parent.width - Theme.u(16)
        height: column.height + Theme.u(26 + 22)
        y: sheetRoot.shown ? parent.height - height - Theme.u(8) : parent.height + Theme.u(40)
        Behavior on y { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtPanel.spring; damping: Motion.qtPanel.damping; epsilon: 0.25 } }

        Card {
            anchors.fill: parent
            radius: Theme.u(28)
        }

        Column {
            id: column
            x: Theme.u(22)
            y: Theme.u(26)
            width: parent.width - Theme.u(44)
            spacing: Theme.u(14)

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.u(10)
                Glyph {
                    anchors.verticalCenter: parent.verticalCenter
                    size: Theme.u(22)
                    color: Theme.textSecondary
                    path: "M4 5h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1zM9 21h6M12 17v4"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Approvals.deviceName !== "" ? Approvals.deviceName : "Your computer"
                    color: Theme.textSecondary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                }
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: Approvals.title !== "" ? Approvals.title : sheetRoot.kindTitle
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(22)
                font.weight: Theme.weight(Font.DemiBold)
                lineHeight: Theme.u(28)
                lineHeightMode: Text.FixedHeight
            }

            Column {
                width: parent.width
                spacing: Theme.u(3)
                Repeater {
                    model: sheetRoot.facts
                    Rectangle {
                        required property var modelData
                        required property int index
                        readonly property bool first: index === 0
                        readonly property bool last: index === sheetRoot.facts.length - 1
                        width: parent.width
                        height: Theme.u(46)
                        color: Theme.surface3
                        topLeftRadius: Theme.u(first ? 14 : 6)
                        topRightRadius: Theme.u(first ? 14 : 6)
                        bottomLeftRadius: Theme.u(last ? 14 : 6)
                        bottomRightRadius: Theme.u(last ? 14 : 6)
                        Text {
                            x: Theme.u(14)
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.label
                            color: Theme.textSecondary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(15)
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.u(14)
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width * 0.62)
                            horizontalAlignment: Text.AlignRight
                            elide: Text.ElideRight
                            text: modelData.value
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(15)
                            font.features: { "tnum": 1 }
                        }
                    }
                }
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: sheetRoot.notice !== "" ? sheetRoot.notice
                    : sheetRoot.usePin ? "Enter your PIN to approve"
                    : sheetRoot.fpReady ? "Touch the sensor to approve" : "Approve with your PIN"
                color: Theme.textSecondary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
            }



            // The PIN, when there is no fingerprint or it stopped matching: the
            // lock screen's own pad, since no keyboard can come up over the
            // lock screen.
            PinPad {
                id: pinPad
                objectName: "approve-pin"
                visible: sheetRoot.usePin
                anchors.horizontalCenter: parent.horizontalCenter
                busy: Auth.busy || Approvals.answering
                onSubmitted: (pin) => Auth.verify(pin)
            }

            Item {
                visible: !sheetRoot.fpReady && !sheetRoot.usePin
                width: parent.width
                height: Theme.u(54)
                scale: pinTap.pressed ? 0.97 : 1
                Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
                AccentFill { anchors.fill: parent; radius: Theme.radiusControl }
                Text {
                    anchors.centerIn: parent
                    text: "Use PIN"
                    color: Theme.accentInk
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(17)
                    font.weight: Theme.weight(Font.DemiBold)
                }
                TapHandler {
                    id: pinTap
                    enabled: !Auth.busy && !Approvals.answering
                    onTapped: {
                        sheetRoot.usePin = true
                        pinPad.forceActiveFocus()
                    }
                }
            }

            Rectangle {
                objectName: "approve-deny"
                width: parent.width
                height: Theme.u(54)
                radius: Theme.radiusControl
                color: denyTap.pressed ? Qt.rgba(1, 1, 1, 0.14) : Theme.surface3
                Text {
                    anchors.centerIn: parent
                    text: "Deny"
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(17)
                    font.weight: Theme.weight(Font.Medium)
                }
                TapHandler {
                    id: denyTap
                    enabled: !Approvals.answering
                    onTapped: Approvals.deny()
                }
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: sheetRoot.fpReady && !sheetRoot.usePin
                text: "Use PIN"
                color: Theme.accentText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(15)
                TapHandler {
                    onTapped: {
                        sheetRoot.usePin = true
                        pinPad.forceActiveFocus()
                    }
                }
            }
            // Fingerprint: the target to touch, over the sensor, pulsing
            // while it listens. The card reaches down to it: from the row's
            // bottom (the card's padding above the screen edge) up to the
            // sensor's centre.
            Item {
                id: fpRow
                readonly property real toSensor: sheetRoot.height - Theme.u(8 + 22) - sheetRoot.fpY
                width: parent.width
                height: sheetRoot.fpPlaced ? Math.max(Theme.u(14 + 92), toSensor + Theme.u(46 + 14)) : Theme.u(14 + 92)
                visible: sheetRoot.fpReady && !sheetRoot.usePin
                Rectangle {
                    id: fpButton
                    objectName: "approve-fingerprint"
                    x: sheetRoot.fpPlaced ? sheetRoot.fpX - sheet.x - Theme.u(22) - width / 2 : (parent.width - width) / 2
                    y: sheetRoot.fpPlaced ? fpRow.height - fpRow.toSensor - height / 2 : parent.height - height
                    width: Theme.u(92)
                    height: width
                    radius: Theme.u(24)
                    color: Theme.accentSoft
                    border.width: Theme.u(1.5)
                    border.color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.6)
                    Accessible.role: Accessible.Button
                    Accessible.name: "Approve with fingerprint"
                    FingerprintMark {
                        anchors.centerIn: parent
                        size: Theme.u(46)
                        color: Theme.accent
                    }
                    Rectangle {
                        id: pulse
                        anchors.centerIn: parent
                        width: parent.width
                        height: width
                        radius: parent.radius
                        color: "transparent"
                        border.width: Theme.u(2)
                        border.color: Theme.accent
                        opacity: 0
                        SequentialAnimation on scale {
                            running: sheetRoot.fpWanted && !Theme.reducedMotion
                            loops: Animation.Infinite
                            NumberAnimation { from: 1; to: 1.24; duration: 1440; easing.type: Easing.OutCubic }
                            PauseAnimation { duration: 960 }
                        }
                        SequentialAnimation on opacity {
                            running: sheetRoot.fpWanted && !Theme.reducedMotion
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.35; to: 0; duration: 1440; easing.type: Easing.OutCubic }
                            PauseAnimation { duration: 960 }
                        }
                    }
                }
            }
        }
    }
}
