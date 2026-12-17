import QtQuick
import WildShell

// The level fill of a tall rounded slider: everything below fillHeight,
// cut to the slider's rounded outline, as CSS overflow: hidden draws it.
// The gradient runs from the fill's top edge to the bottom.
Item {
    id: fill
    property real fillHeight: 0
    property real radius: 0
    property color topColor: "#ffffff"
    property color bottomColor: "#ffffff"

    Item {
        y: fill.height - fill.fillHeight
        width: fill.width
        height: fill.fillHeight
        clip: true
        Rectangle {
            y: -parent.y
            width: fill.width
            height: fill.height
            radius: fill.radius
            gradient: Gradient {
                GradientStop { position: Math.min(0.999, 1 - fill.fillHeight / Math.max(1, fill.height)); color: fill.topColor }
                GradientStop { position: 1; color: fill.bottomColor }
            }
        }
    }
}
