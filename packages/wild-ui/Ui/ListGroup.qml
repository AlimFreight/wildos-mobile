import QtQuick

// A grouped list as the Settings board draws it: every row is a slab of its
// own (#1a1d23, 4 corners), 3 points apart, and the group's outer corners
// are 16. No borders, no dividers. The group draws the slabs behind its
// rows, so anything put in it (rows, sliders, choices) gets one; rows keep
// 18 points of side padding inside their slab.
Item {
    id: group
    default property alias rows: column.data
    property real padding: 18
    // Extra room above the first row and below the last, inside their slabs.
    property real verticalPadding: 0
    property var slabs: []

    implicitHeight: column.height + Theme.u(verticalPadding) * 2
    height: implicitHeight

    Repeater {
        model: group.slabs
        Rectangle {
            required property var modelData
            x: 0
            y: modelData.y
            width: group.width
            height: modelData.h
            color: Theme.card
            topLeftRadius: Theme.u(modelData.first ? 16 : 4)
            topRightRadius: Theme.u(modelData.first ? 16 : 4)
            bottomLeftRadius: Theme.u(modelData.last ? 16 : 4)
            bottomRightRadius: Theme.u(modelData.last ? 16 : 4)
        }
    }

    Column {
        id: column
        x: Theme.u(group.padding)
        y: Theme.u(group.verticalPadding)
        width: group.width - 2 * x
        spacing: Theme.u(3)
        onPositioningComplete: {
            const shown = []
            for (let i = 0; i < children.length; ++i) {
                const c = children[i]
                if (!c.visible || c.height <= 0) {
                    continue
                }
                if (c.showDivider !== undefined) {
                    c.showDivider = false
                }
                shown.push(c)
            }
            const pad = Theme.u(group.verticalPadding)
            group.slabs = shown.map((c, i) => ({
                first: i === 0,
                last: i === shown.length - 1,
                y: y + c.y - (i === 0 ? pad : 0),
                h: c.height + (i === 0 ? pad : 0) + (i === shown.length - 1 ? pad : 0)
            }))
        }
    }
}
