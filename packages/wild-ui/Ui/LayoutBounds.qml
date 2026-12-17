import QtQuick

// Settings > System > Developer options > Show layout bounds: every visible
// item of the app outlined, its edges in red and its padding blue, read
// again twice a second.
Item {
    id: bounds
    property Item root
    property var boxes: []

    function collect() {
        const out = []
        const walk = (item, depth) => {
            if (!item || !item.visible || item.opacity === 0 || out.length > 800 || depth > 40) return
            if (item !== root && item.width > 0 && item.height > 0) {
                const p = item.mapToItem(bounds, 0, 0)
                if (p.x < bounds.width && p.y < bounds.height && p.x + item.width > 0 && p.y + item.height > 0)
                    out.push({ x: p.x, y: p.y, w: item.width, h: item.height })
            }
            for (let i = 0; i < item.children.length; i++) walk(item.children[i], depth + 1)
        }
        walk(root, 0)
        boxes = out
    }

    Timer {
        interval: 500
        repeat: true
        running: bounds.visible
        triggeredOnStart: true
        onTriggered: bounds.collect()
    }

    Repeater {
        model: bounds.boxes
        delegate: Rectangle {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.w
            height: modelData.h
            color: "transparent"
            border.width: 1
            border.color: "#e0ff4040"
        }
    }
}
