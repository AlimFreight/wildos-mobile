import QtQuick
import QtQuick.Shapes
import Wild.Ui

// A message bubble from the Conversation board: 22 point corners with the
// tail corner at 8. Sent: the accent with on-accent text. Received:
// #1d1f21 with white text. Pops in with the board's light spring.
Item {
    id: bubble
    property string text
    property bool outgoing: false
    property real maxWidth: 300
    property bool animateIn: true

    width: Math.min(maxWidth, body.implicitWidth + Theme.u(32))
    height: body.height + Theme.u(22)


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

    Text {
        id: body
        x: Theme.u(16)
        y: Theme.u(11)
        width: Math.min(implicitWidth, bubble.maxWidth - Theme.u(32))
        text: bubble.text
        color: bubble.outgoing ? Theme.accentInk : Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Theme.fs(16)
        lineHeight: Theme.fs(22)
        lineHeightMode: Text.FixedHeight
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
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
