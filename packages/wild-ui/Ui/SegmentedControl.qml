import QtQuick

// Choose one of a few options (Dark, Light, Auto). options is a list of
// [value, label] pairs; current is the chosen value. The white pill slides
// to the choice on the shared curve.
Rectangle {
    id: seg
    property var options: []
    property string current
    property real segmentHeight: 44
    signal picked(string value)

    readonly property int index: {
        for (let i = 0; i < options.length; ++i) {
            if (options[i][0] === current) return i
        }
        return -1
    }
    readonly property real gap: Theme.u(4)
    readonly property real cell: options.length > 0 ? (width - 2 * gap - (options.length - 1) * gap) / options.length : 0

    implicitHeight: Theme.u(segmentHeight) + 2 * gap
    height: implicitHeight
    radius: Theme.u(Theme.radiusSegments)
    color: Theme.surface2b
    Accessible.role: Accessible.PageTabList

    Rectangle {
        visible: seg.index >= 0
        x: seg.gap + seg.index * (seg.cell + seg.gap)
        y: seg.gap
        width: seg.cell
        height: Theme.u(seg.segmentHeight)
        radius: Theme.u(Theme.radiusSegment)
        color: "#ffffff"
        Behavior on x { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
    }

    Repeater {
        model: seg.options
        delegate: Item {
            id: cellItem
            required property var modelData
            required property int index
            x: seg.gap + index * (seg.cell + seg.gap)
            y: seg.gap
            width: seg.cell
            height: Theme.u(seg.segmentHeight)
            Accessible.role: Accessible.RadioButton
            Accessible.name: modelData[1]
            Accessible.checked: seg.index === index
            Label {
                anchors.centerIn: parent
                text: cellItem.modelData[1]
                size: 15
                weight: 600
                color: seg.index === cellItem.index ? Theme.textOnLight : Theme.textPrimary
                Behavior on color { ColorAnimation { duration: Theme.switchMs } }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: seg.picked(cellItem.modelData[0])
            }
        }
    }
}
