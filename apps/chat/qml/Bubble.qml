import QtQuick
import QtQuick.Shapes
import Wild.Ui

// A message bubble from the Conversation board: 22 point corners with the
// tail corner at 8. Sent: the accent with on-accent text. Received:
// #1d1f21 with white text. Content goes inside, padded 16 by 11 as the
// board's text is. Pops in with the board's light spring.
Item {
    id: bubble
    property bool outgoing: false
    property bool animateIn: false
    property real padX: Theme.u(16)
    property real padY: Theme.u(11)
    default property alias content: column.data
    property alias spacing: column.spacing
    readonly property real innerWidth: column.width

    implicitWidth: column.implicitWidth + 2 * padX
    implicitHeight: column.implicitHeight + 2 * padY


    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            strokeWidth: 0
            fillColor: bubble.outgoing ? Theme.accent : Theme.surface2
            PathRectangle {
                width: bubble.width
                height: bubble.height
                radius: Theme.u(22)
                bottomRightRadius: bubble.outgoing ? Theme.u(8) : Theme.u(22)
                bottomLeftRadius: bubble.outgoing ? Theme.u(22) : Theme.u(8)
            }
        }
    }

    Column {
        id: column
        x: bubble.padX
        y: bubble.padY
        width: bubble.width - 2 * bubble.padX
        spacing: Theme.u(6)
    }

    // m-pop: up 10 points and from 92%, 450 ms on a slight overshoot.
    transform: Translate { id: rise; y: 0 }
    Component.onCompleted: if (animateIn && !Theme.reducedMotion) pop.start()
    ParallelAnimation {
        id: pop
        NumberAnimation { target: bubble; property: "opacity"; from: 0; to: 1; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: bubble; property: "scale"; from: 0.92; to: 1; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: rise; property: "y"; from: Theme.u(10); to: 0; duration: 450; easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
    }
}
