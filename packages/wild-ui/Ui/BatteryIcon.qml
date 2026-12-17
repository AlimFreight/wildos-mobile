import QtQuick
import QtQuick.Shapes

// The status bar battery (Status bar board): the percentage as text, then a
// slim outline filled to the level with nothing inside it. Amber in
// battery saver, red under 20%, a bolt over the fill while charging.
// The outline is 25 by 12 at size 12.
Row {
    id: battery
    property int level: 100
    property bool charging: false
    property bool saver: false
    // Settings > Battery > Battery percentage.
    property bool showPercent: true
    property real size: Theme.u(12)
    // The ink: white over the wallpaper and dark pages, dark over light ones.
    property color color: Theme.textPrimary
    // Low and saver keep their meaning on either ink, in a tone that reads
    // on what is behind it.
    readonly property bool onLight: Theme.luminance(color) < 0.5
    readonly property color tint: level < 20 && !charging ? (onLight ? "#c5221f" : "#ff5a4a")
                                : saver ? (onLight ? "#8a5a00" : "#ffcf5a") : color
    // The fill is 19 units wide when full.
    readonly property real fillWidth: 19 * Math.max(0, Math.min(100, level)) / 100

    spacing: size * 4 / 12
    Accessible.role: Accessible.StaticText
    Accessible.name: qsTr("Battery %1%").arg(level) + (charging ? qsTr(", charging") : "")

    Text {
        visible: battery.showPercent
        anchors.verticalCenter: parent.verticalCenter
        text: battery.level + "%"
        color: battery.color
        font.family: Theme.fontUi
        font.pixelSize: battery.size * 13 / 12
        font.weight: Theme.weight(Font.DemiBold)
        font.features: { "tnum": 1 }
        Accessible.ignored: true
    }

    Item {
        anchors.verticalCenter: parent.verticalCenter
        width: battery.size * 25 / 12
        height: battery.size

        Item {
            width: 25
            height: 12
            transform: Scale { xScale: battery.size / 12; yScale: battery.size / 12 }

            Rectangle {
                x: 0; y: 0.3; width: 22.4; height: 11.4; radius: 4
                color: "transparent"
                border.width: 1.2
                border.color: Qt.rgba(battery.tint.r, battery.tint.g, battery.tint.b, 0.45)
            }
            Rectangle {
                x: 2; y: 2; height: 8; radius: 2
                width: Math.max(battery.level > 0 ? 2.5 : 0, battery.fillWidth)
                color: battery.tint
            }
            Rectangle {
                x: 22.9; y: 4.3; width: 1.4; height: 3.4; radius: 0.7
                color: battery.tint
                opacity: 0.45
            }
            Shape {
                visible: battery.charging
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    fillColor: battery.onLight ? "#ffffff" : "#000000"
                    strokeColor: battery.color
                    strokeWidth: 0.6
                    PathSvg { path: "M12.5 1.8 9 7h2.6l-1.2 3.4L14 5.2h-2.6z" }
                }
            }
        }
    }
}
