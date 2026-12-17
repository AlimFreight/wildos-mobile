// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// Bookmarks and history, kept only on this phone (Angelfish's SQLite tables).
Page {
    id: page
    property var browser
    property string mode: "bookmarks"
    title: qsTr("Bookmarks and history")

    BookmarksHistoryModel {
        id: entries
        bookmarks: page.mode === "bookmarks"
        history: page.mode === "history"
        filter: search.text
        limit: 300
    }

    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        options: [["bookmarks", qsTr("Bookmarks")], ["history", qsTr("History")]]
        current: page.mode
        onPicked: (v) => page.mode = v
    }
    Gap { size: 12 }
    SearchField {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: page.mode === "bookmarks" ? qsTr("Search bookmarks") : qsTr("Search history")
    }
    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: entries.count > 0
        Repeater {
            model: entries
            delegate: ListRow {
                // Not "title": that would be ListRow's own title, bound to itself.
                required property var model
                readonly property string url: model.url
                title: model.title || model.url
                subtitle: page.mode === "history" ? Web.displayHost(model.url) + "  ·  " + model.when : Web.displayHost(model.url)
                icon: "globe"
                chevron: false
                onClicked: {
                    page.browser.open(url)
                    page.pageStack.pop()
                }
                Item {
                    width: Theme.u(44)
                    height: Theme.u(44)
                    Icon { anchors.centerIn: parent; name: "trash"; size: 18; color: Theme.textSecondary }
                    Pressable {
                        anchors.fill: parent
                        radius: width / 2
                        onClicked: page.mode === "bookmarks" ? Storage.removeBookmark(url) : Storage.removeFromHistory(url)
                        Accessible.name: qsTr("Remove")
                    }
                }
            }
        }
    }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        visible: entries.count === 0
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        color: Theme.textSecondary
        size: 15
        text: search.text.length > 0 ? qsTr("Nothing matches.")
              : page.mode === "bookmarks" ? qsTr("Pages you bookmark from the menu show up here.")
                                          : qsTr("Pages you visit show up here. Private tabs are never kept.")
    }

    Gap { size: 20 }
    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: page.mode === "history" && entries.count > 0
        text: qsTr("Clear history")
        style: "destructive"
        size: "medium"
        onClicked: confirm.open = true
    }

    overlay: ConfirmSheet {
        id: confirm
        anchors.fill: parent
        open: false
        title: qsTr("Clear all history?")
        body: qsTr("Every page in Browser's history on this phone is forgotten. Bookmarks stay.")
        confirmText: qsTr("Clear history")
        destructive: true
        onConfirmed: { Storage.clearHistory(); open = false }
        onCancelled: open = false
    }
}
