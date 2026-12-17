import QtQuick
import QtQuick.Shapes
import Wild.Ui
import WildStore

// The featured app card from the Store board: 196 high, radius 22, the
// 150 degree blue to violet to rose gradient, a #1d1f21 disc in the top
// right corner behind the icon, the name, summary and a white Get
// button.
Item {
    id: card
    property var app: ({})
    signal openPage(string id)

    implicitHeight: Theme.u(196)
    Accessible.role: Accessible.Button
    Accessible.name: (app.name || "") + ", " + (app.summary || "")

    readonly property real r: Theme.u(22)

    Shape {
        id: bg
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        // linear-gradient(150deg, ...): the line runs at 150 degrees through
        // the centre, as long as the box's projection onto it.
        readonly property real dx: Math.sin(150 * Math.PI / 180)
        readonly property real dy: -Math.cos(150 * Math.PI / 180)
        readonly property real half: (Math.abs(card.width * dx) + Math.abs(card.height * dy)) / 2

        ShapePath {
            strokeColor: "transparent"
            strokeWidth: 0
            fillGradient: LinearGradient {
                x1: card.width / 2 - bg.dx * bg.half
                y1: card.height / 2 - bg.dy * bg.half
                x2: card.width / 2 + bg.dx * bg.half
                y2: card.height / 2 + bg.dy * bg.half
                GradientStop { position: 0; color: "#2b3f8f" }
                GradientStop { position: 0.5; color: "#6a3f9e" }
                GradientStop { position: 1; color: "#d0677a" }
            }
            PathRectangle {
                width: card.width
                height: card.height
                radius: card.r
            }
        }

        // The 190 point disc at right -30, top -30, cut by the card's
        // rounded corner: along the top edge, round the corner, down the
        // right edge, then back along the disc.
        ShapePath {
            id: disc
            strokeColor: "transparent"
            strokeWidth: 0
            fillColor: "#1d1f21"
            readonly property real rad: Theme.u(95)
            readonly property real cx: card.width + Theme.u(30) - rad
            readonly property real cy: rad - Theme.u(30)
            readonly property real topX: cx - Math.sqrt(rad * rad - cy * cy)
            readonly property real sideY: cy + Math.sqrt(rad * rad - (card.width - cx) * (card.width - cx))
            startX: topX
            startY: 0
            PathLine { x: card.width - card.r; y: 0 }
            PathArc { x: card.width; y: card.r; radiusX: card.r; radiusY: card.r }
            PathLine { x: card.width; y: disc.sideY }
            PathArc { x: disc.topX; y: 0; radiusX: disc.rad; radiusY: disc.rad }
        }
    }

    AppIconImage {
        x: card.width - Theme.u(18) - width
        y: Theme.u(18)
        size: 84
        source: card.app.icon || ""
        name: card.app.name || ""
        appId: card.app.id || ""
    }

    Column {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(18)
        anchors.right: get.left
        anchors.rightMargin: Theme.u(12)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(18)
        spacing: Theme.u(3)
        Label {
            width: parent.width
            text: card.app.name || ""
            size: 22
            weight: 600
            tracking: -0.01
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: card.app.summary || ""
            size: 15
            opacity: 0.88
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }

    Pressable {
        anchors.fill: parent
        radius: card.r
        onClicked: card.openPage(card.app.id)
    }

    GetButton {
        id: get
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(18)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(18)
        light: true
        buttonHeight: 42
        app: card.app
        onOpenPage: card.openPage(card.app.id)
    }
}
