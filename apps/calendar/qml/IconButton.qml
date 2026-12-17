// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Wild.Ui

// Wild.Ui's 44 point round button, for glyphs Icons does not have.
Rectangle {
    id: button
    property string path
    property bool filled: false
    property color iconColor: Theme.textPrimary
    property real iconSize: 22
    property string label
    signal clicked()

    implicitWidth: Theme.u(44)
    implicitHeight: Theme.u(44)
    radius: width / 2
    color: Theme.surface2
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.Button
    Accessible.name: label

    Icon {
        anchors.centerIn: parent
        path: button.path
        size: button.iconSize
        filled: button.filled
        color: button.iconColor
    }
    Pressable {
        anchors.fill: parent
        radius: parent.radius
        onClicked: button.clicked()
    }
}
