// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui

// A Wild.Ui Sheet over a half-dark scrim, the way the Share board dims what
// is behind. Fills its parent; the sheet is as tall as its content.
Item {
    id: frame
    property bool open: false
    property bool dismissable: true
    property alias spacing: sheet.spacing
    default property alias content: holder.data
    signal closed()

    anchors.fill: parent
    visible: open || scrim.opacity > 0

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#000000"
        opacity: frame.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        MouseArea {
            anchors.fill: parent
            enabled: frame.open
            onClicked: if (frame.dismissable) frame.closed()
        }
    }

    Sheet {
        id: sheet
        anchors.bottom: parent.bottom
        width: parent.width
        height: Math.min(frame.height - Theme.topInset - Theme.u(12),
                         holder.childrenRect.height + Theme.u(10 + 5 + sheet.spacing + 36))
        open: frame.open
        dismissable: frame.dismissable
        onClosed: frame.closed()
        Column {
            id: holder
            width: parent.width
            spacing: Theme.u(12)
        }
    }
}
