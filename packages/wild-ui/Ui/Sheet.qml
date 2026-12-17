import QtQuick

// A bottom sheet: #121316, a #25272a top border, 32 point top corners and a
// grabber. It rises from the bottom edge on the shared curve when open is
// set, and can be dragged down to close. Put content inside; it is laid out
// in a column with 20 points of side padding. Anchor or size the sheet's
// height yourself (the customise boards start it at 396 to 404).
Item {
    id: sheet
    property bool open: true
    property bool dismissable: true
    property real spacing: 16
    default property alias content: column.data
    signal closed()

    // Back closes an open sheet that can be dismissed.
    readonly property bool takesBack: open && dismissable && visible
    onTakesBackChanged: takesBack ? BackHandlers.add(sheet, () => { Trace.log("back sheet"); sheet.closed() }) : BackHandlers.remove(sheet)
    Component.onDestruction: BackHandlers.remove(sheet)

    clip: false
    Accessible.role: Accessible.Pane

    Item {
        id: body
        width: parent.width
        height: parent.height
        y: sheet.open ? Math.max(0, drag.offset) : sheet.height
        Behavior on y {
            enabled: (!drag.active) && !Theme.reducedMotion
            SpringAnimation { spring: Theme.qtPanel.spring; damping: Theme.qtPanel.damping; epsilon: 0.25 }
        }

        Rectangle {
            anchors.fill: parent
            anchors.bottomMargin: -radius
            color: Theme.bgSheet
            radius: Theme.u(Theme.radiusSheet)
            border.color: Theme.sheetBorder
            border.width: 1
        }

        Rectangle {
            id: grabber
            y: Theme.u(10)
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(44)
            height: Theme.u(5)
            radius: height / 2
            color: Theme.skeleton
        }

        MouseArea {
            id: drag
            property real startY: 0
            property real offset: 0
            property bool active: false
            width: parent.width
            height: Theme.u(32)
            enabled: sheet.dismissable
            onPressed: (m) => { startY = m.y; active = true }
            onPositionChanged: (m) => { offset = Math.max(0, offset + m.y - startY) }
            onReleased: {
                active = false
                if (offset > Theme.u(90)) {
                    sheet.closed()
                }
                offset = 0
            }
            // Taken away (the system's edge swipe, the window losing the
            // touch): back where it was. Left active, the sheet would stay
            // part way down with its animation off.
            onCanceled: {
                active = false
                offset = 0
            }
        }

        Column {
            id: column
            x: Theme.u(20)
            y: grabber.y + grabber.height + Theme.u(sheet.spacing)
            width: parent.width - 2 * x
            spacing: Theme.u(sheet.spacing)
        }
    }
}
