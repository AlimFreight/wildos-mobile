// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// What shows above the address bar while typing: a search for the text,
// then matching bookmarks and history from this phone. Nothing typed here
// leaves the phone until it is submitted (no search suggestions service).
Rectangle {
    id: root
    property string filter
    property bool privateMode: false
    signal picked(string text)

    color: Theme.bgPage

    BookmarksHistoryModel {
        id: matches
        bookmarks: true
        history: !root.privateMode
        filter: root.filter
        limit: 30
    }

    // The search for what was typed, nearest the thumb.
    Item {
        id: searchRow
        anchors.bottom: parent.bottom
        width: parent.width
        height: root.filter.trim().length > 0 ? Theme.u(64) : 0
        visible: height > 0
        Rectangle { width: parent.width; height: 1; color: Theme.surface2 }
        Item {
            anchors.fill: parent
            Row {
                x: Theme.u(22)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(14)
                Icon { name: "search"; size: 20; anchors.verticalCenter: parent.verticalCenter }
                Label {
                    width: list.width - Theme.u(22 * 2 + 34)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Search %1 for “%2”").arg(Settings.searchName()).arg(root.filter.trim())
                    elide: Text.ElideRight
                    size: 16
                    weight: 500
                }
            }
            Pressable { anchors.fill: parent; onClicked: root.picked(root.filter) }
        }
    }

    ScrollList {
        id: list
        anchors.top: parent.top
        anchors.bottom: searchRow.top
        width: parent.width
        anchors.topMargin: Theme.u(8)
        verticalLayoutDirection: ListView.BottomToTop
        model: matches
        delegate: Item {
            required property string url
            required property string title
            required property bool bookmark
            width: list.width
            height: Theme.u(60)
            Row {
                x: Theme.u(22)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(14)
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    path: bookmark ? "M7 3h10a1 1 0 0 1 1 1v17l-6-4-6 4V4a1 1 0 0 1 1-1z" : Icons.restart
                    size: 20
                    color: Theme.textSecondary
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: list.width - Theme.u(22 * 2 + 34)
                    Label { width: parent.width; text: title || url; size: 16; weight: 500; elide: Text.ElideRight }
                    Label { width: parent.width; text: Web.displayHost(url); size: 13; color: Theme.textSecondary; elide: Text.ElideRight }
                }
            }
            Pressable { anchors.fill: parent; onClicked: root.picked(url) }
        }
    }
}
