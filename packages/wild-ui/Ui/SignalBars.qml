import QtQuick

// Mobile signal as four bars (polish doc W2, Status bar board), the bars
// the signal does not reach dimmed to 25%, with the network type before
// them ("5G", "LTE"), a cross for no service and R while roaming.
// 17 by 12 at size 12.
Row {
    id: bars
    property int level: 4
    property string network: ""
    property bool noService: false
    property bool roaming: false
    property color color: Theme.textPrimary
    property real size: Theme.u(12)

    spacing: size / 6

    Text {
        visible: bars.network !== "" && !bars.noService
        anchors.verticalCenter: parent.verticalCenter
        text: bars.network
        color: bars.color
        font.family: Theme.fontUi
        font.pixelSize: bars.size * 10 / 12
        font.weight: Theme.weight(Font.Bold)
        font.letterSpacing: -0.02 * bars.size * 10 / 12
    }
    Item {
        width: bars.size * 17 / 12
        height: bars.size
        readonly property real k: height / 12
        Repeater {
            model: 4
            Rectangle {
                required property int index
                x: index * 4.6 * parent.k
                width: 3 * parent.k
                height: (4 + index * 2.5 + (index === 3 ? 0.5 : 0)) * parent.k
                y: parent.height - height
                radius: parent.k
                color: bars.color
                opacity: bars.noService ? 0.25 : index < bars.level ? 1 : 0.25
            }
        }
        // No service: a cross over the bars.
        Text {
            visible: bars.noService
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: -parent.k
            text: "×"
            color: bars.color
            font.pixelSize: parent.height * 0.9
            font.weight: Theme.weight(Font.Bold)
        }
        Text {
            visible: bars.roaming && !bars.noService
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.topMargin: -parent.k * 2
            text: "R"
            color: bars.color
            font.family: Theme.fontUi
            font.pixelSize: parent.height * 0.62
            font.weight: Theme.weight(Font.Bold)
        }
    }
}
