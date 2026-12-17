import QtQuick

// The rubber band at the ends of any Flickable, ListView or GridView (polish
// doc M4, iOS's): pulled past an edge the content follows the finger with
// growing resistance, offset = (1 - 1 / (pull x 0.55 / size + 1)) x size,
// and springs back when let go. It replaced Android's stretch, which scaled
// the page and read as the page distorting.
//
//   ListView { id: list; ... }
//   Stretch { target: list }
//
// Wild.Ui's Page, ScrollList and ScrollGrid already have one.
QtObject {
    id: band
    property Flickable target
    // Content that fits does not move at all, as on Android, where a list
    // with nothing to scroll does not overscroll: a short page or a row of
    // three favourites dragged about read as broken. Set always for a view
    // that must still be pulled when it fits (pull to refresh).
    property bool always: false
    readonly property bool fits: !!target && target.atXBeginning && target.atXEnd
                                 && target.atYBeginning && target.atYEnd

    function rubber(over, size) {
        // Reduce motion: no stretch (the brief).
        if (!over || size <= 0 || Theme.reducedMotion) return 0
        const p = Math.abs(over)
        return (over < 0 ? -1 : 1) * (1 - 1 / (p * 0.55 / size + 1)) * size
    }
    readonly property real vertical: target ? rubber(target.verticalOvershoot, target.height) : 0
    readonly property real horizontal: target ? rubber(target.horizontalOvershoot, target.width) : 0

    property Translate offset: Translate {
        x: -band.horizontal
        y: -band.vertical
    }

    // Qt's own overshoot returns to nothing at the end; the band follows it.
    property Transition rebound: Transition {
        NumberAnimation {
            properties: "x,y"
            duration: Theme.moveMs
            easing.type: Easing.Bezier
            easing.bezierCurve: Theme.curve
        }
    }

    function attach() {
        if (!target) return
        target.boundsBehavior = Qt.binding(() => band.always || !band.fits
                                           ? Flickable.DragAndOvershootBounds : Flickable.StopAtBounds)
        target.boundsMovement = Flickable.StopAtBounds
        target.rebound = rebound
        const t = []
        for (let i = 0; i < target.contentItem.transform.length; ++i) t.push(target.contentItem.transform[i])
        if (t.indexOf(offset) < 0) t.push(offset)
        target.contentItem.transform = t
    }
    onTargetChanged: attach()
    Component.onCompleted: attach()
}
