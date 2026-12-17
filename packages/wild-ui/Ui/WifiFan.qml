import QtQuick
import QtQuick.Shapes

// Wi-Fi signal as a fan of three arcs (polish doc W2, Status bar board):
// the levels the signal does not reach are dimmed to 25%. noInternet adds
// the mark for a network with no way out. 16 by 12 at size 12.
//
//   WifiFan { level: 2 }                 3 is full, 0 is the dot only
//   WifiFan { strength: 64 }             or from NetworkManager's 0 to 100
Item {
    id: fan
    property int strength: -1
    property int level: strength < 0 ? 3 : strength >= 67 ? 3 : strength >= 34 ? 2 : strength >= 10 ? 1 : 0
    property bool noInternet: false
    property color color: Theme.textPrimary
    property real size: Theme.u(12)

    implicitWidth: size * 16 / 12
    implicitHeight: size

    Item {
        width: 16
        height: 12
        transform: Scale { xScale: fan.width / 16; yScale: fan.height / 12 }
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: -1
                fillColor: fan.color
                PathSvg { path: "M8 11.6 5.3 8.6A4 4 0 0 1 10.7 8.6Z" }
            }
            ShapePath {
                strokeWidth: -1
                fillColor: Qt.rgba(fan.color.r, fan.color.g, fan.color.b, fan.level >= 2 ? 1 : 0.25)
                PathSvg { path: "M3.1 6.2A7.2 7.2 0 0 1 12.9 6.2L11.6 7.6A5.3 5.3 0 0 0 4.4 7.6Z" }
            }
            ShapePath {
                strokeWidth: -1
                fillColor: Qt.rgba(fan.color.r, fan.color.g, fan.color.b, fan.level >= 3 ? 1 : 0.25)
                PathSvg { path: "M0.6 3.4A11 11 0 0 1 15.4 3.4L14.1 4.9A9.1 9.1 0 0 0 1.9 4.9Z" }
            }
            ShapePath {
                strokeWidth: fan.noInternet ? 1.4 : 0
                strokeColor: fan.noInternet ? fan.color : "transparent"
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathSvg { path: "M14.5 7.5v2.6M14.5 11.6v0.1" }
            }
        }
    }
}
