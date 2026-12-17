import QtQuick
import QtQuick.Shapes
import WildShell
import WildShell.Backend
import Wild.Ui as WUi

// The status bar ("Status bar" board, GrapheneOS's layout), the same on
// every screen. Left: the time (the padlock and "Locked" on the lock
// screen), then up to three notification icons and a dot for more. Right,
// in this order, each only while it is on or in use: the camera or
// microphone or location chip (green for 2 s, then a green dot), do not disturb,
// vibrate or silent, Bluetooth while connected, VPN, hotspot, location in
// use, sensors off, airplane; at most four of them, the last dropped
// first. Then the Wi-Fi fan, the mobile bars and the battery, always.
Item {
    id: bar
    property bool locked: false
    property bool showTime: true
    // White over the wallpaper and dark panels; the shell's own bar turns it
    // dark over a light app or panel (TopEdge).
    property color ink: Theme.wallText
    implicitHeight: Theme.u(44)

    // Paths on a 24 unit grid from the board's icon sheet. stroke is drawn
    // as a 2 unit line, fill as a solid shape with even-odd holes.
    readonly property var icons: ({
        dnd: { fill: "M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0zM6.5 10.6h11v2.8h-11z" },
        vibrate: { stroke: "M10 3h4a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-4a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2zM4 8v8M20 8v8" },
        silent: { stroke: "M18 8a6 6 0 0 0-9.3-5M6 8c0 7-3 9-3 9h14M13.7 21a2 2 0 0 1-3.4 0M3 3l18 18" },
        bluetooth: { stroke: "M7 7l10 10-5 5V2l5 5L7 17" },
        vpn: { stroke: "M3.5 14.5a4 4 0 1 0 8 0a4 4 0 1 0 -8 0M10.5 11.5 20 2M16 6l3 3M14 8l2 2", width: 2.2 },
        hotspot: { stroke: "M8 17a5.5 5.5 0 1 1 8 0M5 20a9.5 9.5 0 1 1 14 0", fill: "M10 13a2 2 0 1 0 4 0a2 2 0 1 0 -4 0z" },
        locationChip: { stroke: "M12 21s-7-6.1-7-11.5a7 7 0 0 1 14 0C19 14.9 12 21 12 21zM9.5 9.5a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0", width: 2 },
        location: { fill: "M12 22s7-6.2 7-12a7 7 0 0 0-14 0c0 5.8 7 12 7 12zM9.5 10a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0z" },
        sensorsOff: { stroke: "M9 12a3 3 0 1 0 6 0a3 3 0 1 0 -6 0M5.6 5.6a9 9 0 0 0 0 12.8M18.4 5.6a9 9 0 0 1 0 12.8M3 3l18 18" },
        airplane: { fill: "M21 16v-2l-8-5V3.5a1.5 1.5 0 0 0-3 0V9l-8 5v2l8-2.5V19l-2 1.5V22l3.5-1 3.5 1v-1.5L13 19v-5.5z" },
        // The chip's video camera, as the StatusBar board draws it.
        camera: { stroke: "M15 10l5-3v10l-5-3M3 7h12v10H3z", width: 2 },
        mic: { stroke: "M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1 -6 0v-5a3 3 0 0 1 3 -3zM5 11a7 7 0 0 0 14 0M12 18v3", width: 2 },
        message: { stroke: "M21 12a8.5 8.5 0 0 1-12.6 7.4L3 21l1.6-5.2A8.5 8.5 0 1 1 21 12z" },
        mail: { stroke: "M5.5 5h13a2.5 2.5 0 0 1 2.5 2.5v9a2.5 2.5 0 0 1 -2.5 2.5h-13a2.5 2.5 0 0 1 -2.5 -2.5v-9a2.5 2.5 0 0 1 2.5 -2.5zM3.5 7l8.5 6 8.5-6" },
        call: { stroke: "M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z" },
        bell: { stroke: "M6 8a6 6 0 0 1 12 0c0 7 3 9 3 9H3s3-2 3-9M10.3 21a1.94 1.94 0 0 0 3.4 0" }
    })

    component StatusGlyph: Item {
        id: glyph
        property var icon: ({})
        property color color: bar.ink
        property real size: Theme.u(14)
        width: size
        height: size
        Item {
            width: 24
            height: 24
            transform: Scale { xScale: glyph.size / 24; yScale: glyph.size / 24 }
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: glyph.icon.stroke ? (glyph.icon.width || 2) : -1
                    strokeColor: glyph.icon.stroke ? glyph.color : "transparent"
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: glyph.icon.stroke || "" }
                }
                ShapePath {
                    strokeWidth: -1
                    fillColor: glyph.icon.fill ? glyph.color : "transparent"
                    fillRule: ShapePath.OddEvenFill
                    PathSvg { path: glyph.icon.fill || "" }
                }
            }
        }
    }

    // A notification's app shown by what it is, as GrapheneOS shows apps'
    // monochrome icons: messages, mail, calls, otherwise a bell.
    function notificationIcon(app) {
        const a = app.toLowerCase()
        if (/messag|chat|signal|telegram|molly|sms|texts/.test(a)) return icons.message
        if (/mail|thunderbird|geary/.test(a)) return icons.mail
        if (/phone|call|dialer/.test(a)) return icons.call
        return icons.bell
    }

    // The camera, microphone or location chip: green with its icon for 2 s, then a dot
    // that stays while it is in use.
    // Location takes the same green chip and dot as the camera and the
    // microphone (the board's "Location in use" state).
    readonly property bool sensorInUse: System.cameraInUse || System.microphoneInUse || System.locationInUse
    // Each new thing in use shows the chip again, not only the first.
    readonly property int sensorsInUse: (System.cameraInUse ? 1 : 0) | (System.microphoneInUse ? 2 : 0)
                                        | (System.locationInUse ? 4 : 0)
    property int sensorsSeen: 0
    property bool chipShown: false
    onSensorsInUseChanged: {
        if (sensorsInUse & ~sensorsSeen) {
            chipShown = true
            chipTimer.restart()
        } else if (!sensorInUse) {
            chipShown = false
        }
        sensorsSeen = sensorsInUse
    }
    Timer { id: chipTimer; interval: 2000; onTriggered: bar.chipShown = false }

    readonly property bool sensorsOff: !System.cameraAllowed && !System.microphoneAllowed && !System.locationAllowed
    // The state icons before Wi-Fi, in the board's order, at most four.
    readonly property var states: {
        const s = []
        if (System.doNotDisturb) s.push(icons.dnd)
        if (System.ringer === "vibrate") s.push(icons.vibrate)
        else if (System.ringer === "silent") s.push(icons.silent)
        if (System.bluetoothConnected) s.push(icons.bluetooth)
        if (System.vpn) s.push(icons.vpn)
        if (System.hotspot) s.push(icons.hotspot)
        // The pin after the chip has gone, so the dot says which.
        if (System.locationInUse && !chipShown) s.push(icons.location)
        if (sensorsOff) s.push(icons.sensorsOff)
        if (QuickSettings.airplane) s.push(icons.airplane)
        return s.slice(0, sensorInUse ? 3 : 4)
    }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(30)
        anchors.top: parent.top
        anchors.topMargin: Theme.u(16)
        spacing: Theme.u(6)
        StatusGlyph {
            visible: bar.locked
            anchors.verticalCenter: parent.verticalCenter
            icon: ({ stroke: "M6 11h12a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-12a2 2 0 0 1 -2 -2v-7a2 2 0 0 1 2 -2zM8 11V7a4 4 0 0 1 8 0v4", width: 2.4 })
        }
        Rectangle {
            visible: ScreenRecorder.recording && !bar.locked
            anchors.verticalCenter: parent.verticalCenter
            height: Theme.u(20)
            width: recordRow.width + Theme.u(14)
            radius: Theme.u(7)
            color: "#e5484d"
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Stop screen recording")
            Row {
                id: recordRow
                anchors.centerIn: parent
                spacing: Theme.u(5)
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(6)
                    height: width
                    radius: Theme.u(1.5)
                    color: "#ffffff"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Math.floor(ScreenRecorder.seconds / 60) + ":" + String(ScreenRecorder.seconds % 60).padStart(2, "0")
                    color: "#ffffff"
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(12)
                    font.weight: Theme.weight(Font.DemiBold)
                    font.features: { "tnum": 1 }
                }
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -Theme.u(8)
                onClicked: ScreenRecorder.stop()
            }
        }
        Text {
            text: bar.locked ? qsTr("Locked") : Clock.time
            visible: bar.locked || bar.showTime
            color: bar.ink
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15)
            font.weight: Theme.weight(Font.DemiBold)
        }
        // Notification icons, not on the lock screen (its card counts them).
        Row {
            visible: !bar.locked && Notifications.recentApps.length > 0
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: Theme.u(2)
            spacing: Theme.u(5)
            Repeater {
                model: bar.locked ? [] : Notifications.recentApps.slice(0, 3)
                StatusGlyph {
                    required property string modelData
                    icon: bar.notificationIcon(modelData)
                }
            }
            Rectangle {
                visible: Notifications.recentApps.length > 3
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(4)
                height: width
                radius: width / 2
                color: bar.ink
            }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(30)
        anchors.top: parent.top
        anchors.topMargin: Theme.u(16)
        height: Theme.u(18)
        spacing: Theme.u(6)

        // The chip, first in the row, for 2 s after something new is in use
        // (StatusBar board); the dot in the corner then takes over.
        Rectangle {
            visible: bar.sensorInUse && bar.chipShown
            anchors.verticalCenter: parent.verticalCenter
            width: chipRow.width + Theme.u(14)
            height: Theme.u(20)
            radius: height / 2
            color: "#2fbf62"
            Accessible.role: Accessible.StaticText
            Accessible.name: System.cameraInUse ? qsTr("Camera in use")
                             : System.microphoneInUse ? qsTr("Microphone in use") : qsTr("Location in use")
            Row {
                id: chipRow
                anchors.centerIn: parent
                spacing: Theme.u(3)
                StatusGlyph { visible: System.cameraInUse; size: Theme.u(13); icon: bar.icons.camera; color: "#ffffff" }
                StatusGlyph { visible: System.microphoneInUse; size: Theme.u(13); icon: bar.icons.mic; color: "#ffffff" }
                StatusGlyph { visible: System.locationInUse; size: Theme.u(13); icon: bar.icons.locationChip; color: "#ffffff" }
            }
        }
        Repeater {
            model: bar.states
            StatusGlyph {
                required property var modelData
                anchors.verticalCenter: parent.verticalCenter
                icon: modelData
            }
        }
        WUi.WifiFan {
            visible: System.wifiConnected
            anchors.verticalCenter: parent.verticalCenter
            strength: System.wifiStrength
            color: bar.ink
            noInternet: !System.online
        }
        WUi.SignalBars {
            visible: QuickSettings.hasMobileData
            anchors.verticalCenter: parent.verticalCenter
            level: QuickSettings.signalLevel
            network: QuickSettings.network
            noService: QuickSettings.noService
            color: bar.ink
        }
        WUi.BatteryIcon {
            visible: System.hasBattery
            anchors.verticalCenter: parent.verticalCenter
            level: System.battery
            charging: System.charging
            saver: QuickSettings.powerSaver
            showPercent: Style.batteryPercent
            color: bar.ink
        }
    }

    // After the chip: a 7 point green dot on its own in the top right
    // corner, 12 from the edge and 6 from the top, for as long as the
    // camera, microphone or location is in use (StatusBar board).
    Rectangle {
        visible: bar.sensorInUse && !bar.chipShown
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        anchors.top: parent.top
        anchors.topMargin: Theme.u(6)
        width: Theme.u(7)
        height: width
        radius: width / 2
        color: "#2fbf62"
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("Camera, microphone or location in use")
    }
}
