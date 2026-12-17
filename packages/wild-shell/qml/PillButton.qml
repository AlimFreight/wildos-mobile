import QtQuick
import WildShell

// Secondary pill button ("Clear all", "Close all"): 40pt high, #1d1f21,
// 1px border, 15pt semibold. Pressed it gives to 0.96 and its corners
// tighten by 4pt (polish doc T1).
Rectangle {
    id: pill
    property alias text: label.text
    property bool raised: false
    // On the wallpaper side (recent apps, the power menu): the dark tones in
    // either theme.
    property bool onWall: false
    // The pull-down's Clear all is 36pt high, 14pt, 14pt in from each end.
    property real fontSize: Theme.u(15)
    property real padding: Theme.u(16)
    signal clicked()

    height: Theme.u(40)
    width: label.implicitWidth + 2 * padding
    radius: Theme.radiusControl - Theme.u(4) * press.amount
    scale: press.value
    color: onWall ? (tap.pressed ? Theme.wallSurface3 : (raised ? Theme.wallSurface1 : Theme.wallSurface2))
                  : (tap.pressed ? Theme.surface3 : (raised ? Theme.surface1 : Theme.surface2))

    PressScale { id: press; pressed: tap.pressed }

    Text {
        id: label
        anchors.centerIn: parent
        color: pill.onWall ? Theme.wallText : Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: pill.fontSize
        font.weight: Theme.weight(Font.DemiBold)
    }

    TapHandler {
        id: tap
        // Exclusive, so the panel behind does not take the tap as well.
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: pill.clicked()
    }
}
