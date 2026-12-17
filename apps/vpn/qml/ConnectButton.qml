import QtQuick
import QtQuick.Shapes
import Wild.Ui

// The one big control: a 168 point circle. Off, it is the boards' dark
// round button with a power mark; on, it fills with the accent gradient and
// the mark turns into the shield. While connecting an accent arc turns
// around it on the shared curve's timing.
Item {
    id: control
    property string status: "off"
    property bool busy: false
    signal clicked()

    readonly property bool on: status === "on"
    readonly property bool moving: status === "connecting" || status === "disconnecting" || busy

    implicitWidth: Theme.u(168)
    implicitHeight: implicitWidth

    Accessible.role: Accessible.Button
    Accessible.name: on ? qsTr("Disconnect") : moving ? qsTr("Connecting") : qsTr("Connect")

    AccentFill {
        anchors.fill: parent
        radius: width / 2
        opacity: control.on ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Theme.surface2
        border.color: Theme.border
        border.width: 1
        opacity: control.on ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
    }

    Shape {
        id: spinner
        anchors.fill: parent
        anchors.margins: -Theme.u(6)
        visible: control.moving
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: Theme.u(3)
            capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            PathAngleArc {
                centerX: spinner.width / 2; centerY: spinner.height / 2
                radiusX: spinner.width / 2 - Theme.u(2); radiusY: radiusX
                startAngle: 0; sweepAngle: 90
            }
        }
        RotationAnimator on rotation {
            running: spinner.visible && !Theme.reducedMotion
            from: 0; to: 360
            duration: 1100
            loops: Animation.Infinite
        }
    }

    Icon {
        anchors.centerIn: parent
        size: 56
        name: control.on ? "shield" : "power"
        color: control.on ? Theme.accentInk : Theme.textPrimary
    }
    Icon {
        anchors.centerIn: parent
        visible: control.on
        size: 56
        name: "shieldCheck"
        color: Theme.accentInk
    }

    Pressable {
        anchors.fill: parent
        radius: width / 2
        enabled: !control.busy
        onClicked: control.clicked()
    }
}
