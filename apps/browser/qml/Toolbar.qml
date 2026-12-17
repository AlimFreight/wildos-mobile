// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// The toolbar along the bottom (Browser board, Page): back, forward, a new
// tab on its own #1a1d23 square, the tab count and the menu, each 48 by 44
// with 12 corners, 6 above, 16 at the sides and 28 below on #0c0e12. What
// cannot be done now is at 35%.
Item {
    id: tools
    property bool canGoBack: false
    property bool canGoForward: false
    property int tabCount: 0
    property bool privateMode: false

    signal backClicked()
    signal forwardClicked()
    signal newTabClicked()
    signal tabsClicked()
    signal menuClicked()

    implicitHeight: Theme.u(6 + 44 + 28)

    Rectangle {
        anchors.fill: parent
        color: tools.privateMode ? "#1c1608" : "#0c0e12"
    }

    component ToolButton: Item {
        id: button
        property string glyph
        property bool active: true
        property bool filled: false
        property string label
        signal clicked()
        width: Theme.u(48)
        height: Theme.u(44)
        opacity: active ? 1 : 0.35
        Accessible.role: Accessible.Button
        Accessible.name: label
        Rectangle {
            anchors.fill: parent
            radius: Theme.u(12)
            color: button.filled ? "#1a1d23" : "transparent"
        }
        Icon {
            anchors.centerIn: parent
            visible: button.glyph !== ""
            path: button.glyph
            size: 22
            color: "#ffffff"
        }
        Pressable {
            anchors.fill: parent
            enabled: button.active
            radius: Theme.u(12)
            onClicked: button.clicked()
        }
    }

    Row {
        x: Theme.u(16)
        y: Theme.u(6)
        width: parent.width - 2 * x
        spacing: (width - 5 * Theme.u(48)) / 4
        ToolButton {
            glyph: "M15 5l-7 7 7 7"
            label: qsTr("Back")
            active: tools.canGoBack
            onClicked: tools.backClicked()
        }
        ToolButton {
            glyph: "M9 5l7 7-7 7"
            label: qsTr("Forward")
            active: tools.canGoForward
            onClicked: tools.forwardClicked()
        }
        ToolButton {
            glyph: "M12 5v14M5 12h14"
            filled: true
            label: tools.privateMode ? qsTr("New private tab") : qsTr("New tab")
            onClicked: tools.newTabClicked()
        }
        ToolButton {
            id: tabsButton
            label: qsTr("%n tabs", "", tools.tabCount)
            onClicked: tools.tabsClicked()
            Rectangle {
                anchors.centerIn: parent
                width: Theme.u(22)
                height: width
                radius: Theme.u(6)
                color: "transparent"
                border.color: tools.privateMode ? Theme.privacyOn : "#ffffff"
                border.width: Theme.u(1.8)
                Label {
                    anchors.centerIn: parent
                    text: Math.min(99, tools.tabCount)
                    size: 11
                    weight: 700
                    color: tools.privateMode ? Theme.privacyOn : "#ffffff"
                }
            }
        }
        ToolButton {
            label: qsTr("Menu")
            onClicked: tools.menuClicked()
            Column {
                anchors.centerIn: parent
                spacing: Theme.u(4.1)
                Repeater {
                    model: 3
                    Rectangle { width: Theme.u(2.4); height: width; radius: width / 2; color: "#ffffff" }
                }
            }
        }
    }
}
