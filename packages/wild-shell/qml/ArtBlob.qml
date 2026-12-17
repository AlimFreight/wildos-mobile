import QtQuick
import QtQuick.Shapes
import WildShell

// Album art, or the design's conic-gradient stand-in when the player gives
// none (Home and Lock boards).
Item {
    id: art
    property string source
    property real radius: width / 2
    // conic-gradient(from <angle>deg at <centre>, ...) on the boards.
    property real angle: 210
    property point centre: Qt.point(0.4, 0.6)
    property var stops: ["#ff8a6b", "#7b5cff", "#39c6e8", "#ff8a6b"]

    Shape {
        anchors.fill: parent
        visible: image.status !== Image.Ready
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            fillGradient: ConicalGradient {
                // QML measures angles anticlockwise from 3 o'clock, CSS
                // clockwise from 12.
                angle: 90 - art.angle
                centerX: art.width * art.centre.x
                centerY: art.height * art.centre.y
                GradientStop { position: 0; color: art.stops[0] }
                GradientStop { position: 0.33; color: art.stops[2] }
                GradientStop { position: 0.66; color: art.stops[1] }
                GradientStop { position: 1; color: art.stops[0] }
            }
            PathRectangle {
                width: art.width
                height: art.height
                radius: art.radius
            }
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: art.source
        fillMode: Image.PreserveAspectCrop
        visible: status === Image.Ready
        sourceSize: Qt.size(width * 2, height * 2)
        asynchronous: true
    }
}
