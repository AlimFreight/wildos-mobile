// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// Open tabs (Browser board, Tabs): on #0c0e12, a Tabs and Private switch
// and the menu along the top, the tabs as cards two to a row, and Close
// all, a new tab and Done along the bottom.
Rectangle {
    id: root
    property Item pageStack
    property var browser
    property bool showPrivate: browser.privateMode
    readonly property var tabs: showPrivate ? browser.privateTabsModel : browser.normalTabsModel

    color: "#0c0e12"

    function pick(i) {
        browser.privateMode = showPrivate
        tabs.currentTab = i
        pageStack.pop()
    }
    function back() { pageStack.pop() }

    // Tabs and Private: a 3 point #1a1d23 track, the one shown on #2d3038.
    Rectangle {
        id: modes
        x: Theme.u(12)
        y: Theme.topInset + Theme.u(14)
        height: Theme.u(42)
        width: modeRow.width + Theme.u(6)
        radius: Theme.u(12)
        color: "#1a1d23"
        Row {
            id: modeRow
            anchors.centerIn: parent
            spacing: Theme.u(2)
            Repeater {
                model: [false, true]
                delegate: Rectangle {
                    id: segment
                    required property bool modelData
                    readonly property bool on: root.showPrivate === modelData
                    height: Theme.u(36)
                    width: segRow.width + Theme.u(28)
                    radius: Theme.u(9)
                    color: on ? "#2d3038" : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.ms(200) } }
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData ? qsTr("Private") : qsTr("Tabs")
                    Accessible.selected: on
                    Row {
                        id: segRow
                        anchors.centerIn: parent
                        spacing: Theme.u(8)
                        Rectangle {
                            visible: !segment.modelData
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.u(18)
                            height: width
                            radius: Theme.u(5)
                            color: "transparent"
                            border.color: segLabel.color
                            border.width: Theme.u(1.6)
                            Label {
                                anchors.centerIn: parent
                                text: Math.min(99, root.browser.normalTabsModel.count)
                                size: 10
                                weight: 700
                                color: segLabel.color
                            }
                        }
                        Icon {
                            visible: segment.modelData
                            anchors.verticalCenter: parent.verticalCenter
                            path: "M3 3l18 18M10.6 5.1A10 10 0 0 1 12 5c6 0 9.5 7 9.5 7a17 17 0 0 1-2.6 3.6M6.6 6.6A16.6 16.6 0 0 0 2.5 12S6 19 12 19a9.6 9.6 0 0 0 4.4-1.1M9.9 9.9a3 3 0 0 0 4.2 4.2"
                            size: 18
                            color: segLabel.color
                        }
                        Label {
                            id: segLabel
                            anchors.verticalCenter: parent.verticalCenter
                            text: segment.modelData ? qsTr("Private") : qsTr("Tabs")
                            size: 14
                            weight: 600
                            color: segment.on ? "#ffffff" : Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.65)
                        }
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: parent.radius
                        onClicked: root.showPrivate = segment.modelData
                    }
                }
            }
        }
    }
    // The menu, as on the browsing screen.
    Item {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(12)
        anchors.verticalCenter: modes.verticalCenter
        width: Theme.u(48)
        height: Theme.u(44)
        Column {
            anchors.centerIn: parent
            spacing: Theme.u(4.1)
            Repeater {
                model: 3
                Rectangle { width: Theme.u(2.4); height: width; radius: width / 2; color: "#ffffff" }
            }
        }
        Pressable {
            anchors.fill: parent
            radius: Theme.u(12)
            onClicked: {
                root.pageStack.pop()
                root.browser.openMenu()
            }
            Accessible.name: qsTr("Menu")
        }
    }

    ScrollGrid {
        id: grid
        anchors.top: modes.bottom
        anchors.topMargin: Theme.u(11)
        anchors.bottom: footer.top
        x: Theme.u(7)
        width: parent.width - 2 * x
        cellWidth: width / 2
        cellHeight: Theme.u(38 + 176 + 4 + 10)
        model: root.tabs
        delegate: Item {
            required property int index
            required property url pageurl
            required property string savedTitle
            required property string thumbnail
            width: grid.cellWidth
            height: grid.cellHeight
            TabCard {
                anchors.fill: parent
                anchors.margins: Theme.u(5)
                index: parent.index
                pageurl: parent.pageurl
                savedTitle: parent.savedTitle
                thumbnail: parent.thumbnail
                privateTab: root.showPrivate
                current: root.showPrivate === root.browser.privateMode && parent.index === root.tabs.currentTab
                onPicked: root.pick(parent.index)
                onCloseRequested: root.tabs.closeTab(parent.index)
            }
        }
    }

    // Nothing open: a line for tabs; for private, what private means.
    Label {
        visible: grid.count === 0 && !root.showPrivate
        anchors.horizontalCenter: parent.horizontalCenter
        y: modes.y + modes.height + Theme.u(160)
        text: qsTr("No open tabs")
        size: 16
        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62)
    }
    Column {
        visible: grid.count === 0 && root.showPrivate
        anchors.centerIn: parent
        width: parent.width - Theme.u(88)
        spacing: Theme.u(14)
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(72)
            height: width
            radius: Theme.u(20)
            color: "#1a1d23"
            Icon {
                anchors.centerIn: parent
                path: "M3 3l18 18M10.6 5.1A10 10 0 0 1 12 5c6 0 9.5 7 9.5 7a17 17 0 0 1-2.6 3.6M6.6 6.6A16.6 16.6 0 0 0 2.5 12S6 19 12 19a9.6 9.6 0 0 0 4.4-1.1M9.9 9.9a3 3 0 0 0 4.2 4.2"
                size: 32
                color: "#ffffff"
            }
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("No private tabs")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Private tabs don't keep history, cookies or site data once you close them.")
            size: 15
            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62)
        }
    }

    // Close all, a new tab (a 56 point white square) and Done.
    Item {
        id: footer
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(34)
        x: Theme.u(20)
        width: parent.width - 2 * x
        height: Theme.u(56 + 10)

        Label {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Close all")
            size: 16
            weight: 600
            opacity: grid.count > 0 ? 1 : 0.35
            Pressable {
                anchors.fill: parent
                anchors.margins: -Theme.u(10)
                enabled: grid.count > 0
                onClicked: root.tabs.closeAll()
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: Theme.u(56)
            height: width
            radius: Theme.u(16)
            color: "#ffffff"
            Icon { anchors.centerIn: parent; path: "M12 5v14M5 12h14"; size: 22; color: "#13161b" }
            Pressable {
                anchors.fill: parent
                radius: parent.radius
                onClicked: {
                    root.pageStack.pop()
                    root.browser.newTab(root.showPrivate)
                }
                Accessible.name: root.showPrivate ? qsTr("New private tab") : qsTr("New tab")
            }
        }
        Label {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Done")
            size: 16
            weight: 600
            Pressable {
                anchors.fill: parent
                anchors.margins: -Theme.u(10)
                onClicked: root.back()
            }
        }
    }
}
