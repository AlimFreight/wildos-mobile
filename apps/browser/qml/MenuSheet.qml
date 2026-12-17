// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// The menu (Browser board, Menu): five squares along the top (Forward,
// Bookmark, Download page, Share, Reload), each 52 high with 12 corners on
// #1a1d23, then the rows in four groups: new tabs; bookmarks, history and
// downloads; the page (find, desktop site); and Settings.
SheetFrame {
    id: menu
    property var browser
    property var view: null
    readonly property bool hasPage: !!view && view.url.toString() !== "about:blank" && view.url.toString().length > 0
    property bool bookmarked: false
    onOpenChanged: if (open && hasPage) bookmarked = Storage.isBookmarked(view.url.toString())

    readonly property string bookmarkPath: "M7 3h10a1 1 0 0 1 1 1v17l-6-4-6 4V4a1 1 0 0 1 1-1z"

    function go(fn) {
        open = false
        fn()
    }
    function toggleBookmark() {
        const u = view.url.toString()
        if (bookmarked) {
            Storage.removeBookmark(u)
        } else {
            Storage.addBookmark(u, view.title)
        }
        bookmarked = !bookmarked
        browser.toast(bookmarked ? qsTr("Bookmarked") : qsTr("Bookmark removed"))
    }

    component Square: Rectangle {
        id: square
        property string glyph
        property string label
        property bool filled: false
        property bool active: true
        property color tint: "#ffffff"
        signal clicked()
        height: Theme.u(52)
        radius: Theme.u(12)
        color: "#1a1d23"
        opacity: active ? 1 : 0.35
        Accessible.role: Accessible.Button
        Accessible.name: label
        Icon {
            anchors.centerIn: parent
            path: square.glyph
            size: 22
            filled: square.filled
            color: square.tint
        }
        Pressable {
            anchors.fill: parent
            radius: parent.radius
            enabled: square.active
            onClicked: square.clicked()
        }
    }

    Row {
        id: squares
        width: parent.width
        spacing: Theme.u(6)
        readonly property real cell: (width - 4 * spacing) / 5
        Square {
            width: squares.cell
            glyph: "M9 5l7 7-7 7"
            label: qsTr("Forward")
            active: !!menu.view && menu.view.canGoForward
            onClicked: menu.go(() => menu.view.goForward())
        }
        Square {
            width: squares.cell
            glyph: menu.bookmarkPath
            label: menu.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark")
            filled: menu.bookmarked
            tint: menu.bookmarked ? Theme.accent : "#ffffff"
            active: menu.hasPage && !menu.browser.privateMode
            onClicked: menu.toggleBookmark()
        }
        Square {
            width: squares.cell
            glyph: "M12 4v11M7 10.5l5 5 5-5M5 20h14"
            label: qsTr("Download page")
            active: menu.hasPage
            onClicked: menu.go(() => menu.browser.savePdf())
        }
        Square {
            width: squares.cell
            glyph: "M12 3v12M7 8l5-5 5 5M5 13v6a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2v-6"
            label: qsTr("Share")
            active: menu.hasPage
            onClicked: menu.go(() => menu.browser.sharePage())
        }
        Square {
            width: squares.cell
            glyph: "M20 12a8 8 0 1 1-2.4-5.7M20 4v5h-5"
            label: qsTr("Reload")
            active: menu.hasPage
            onClicked: menu.go(() => menu.view.reload())
        }
    }

    ListGroup {
        width: parent.width
        ListRow {
            title: qsTr("New tab"); icon: "plus"; chevron: false
            onClicked: menu.go(() => menu.browser.newTab(false))
        }
        ListRow {
            title: qsTr("New private tab"); icon: "eyeOff"; iconColor: Theme.privacyOn; chevron: false
            onClicked: menu.go(() => menu.browser.newTab(true))
        }
    }

    ListGroup {
        width: parent.width
        ListRow {
            title: qsTr("Bookmarks"); icon: "bookmark"; chevron: false
            onClicked: menu.go(() => menu.browser.pageStack.push(Qt.resolvedUrl("LibraryPage.qml"), { browser: menu.browser, mode: "bookmarks" }))
        }
        ListRow {
            title: qsTr("History"); icon: "timer"; chevron: false
            onClicked: menu.go(() => menu.browser.pageStack.push(Qt.resolvedUrl("LibraryPage.qml"), { browser: menu.browser, mode: "history" }))
        }
        ListRow {
            title: qsTr("Downloads"); icon: "download"; chevron: false
            subtitle: Downloads.active > 0 ? qsTr("%n in progress", "", Downloads.active) : ""
            onClicked: menu.go(() => menu.browser.pageStack.push(Qt.resolvedUrl("DownloadsPage.qml")))
        }
    }

    ListGroup {
        width: parent.width
        visible: menu.hasPage
        ListRow {
            title: qsTr("Find in page"); icon: "search"; chevron: false
            onClicked: menu.go(() => { menu.browser.finding = true })
        }
        // The page as a computer gets it: laid out at the panel's own width
        // and asked for with a desktop browser's name.
        ListRow {
            title: qsTr("Desktop site"); icon: "desktop"; chevron: false
            onClicked: desktopSwitch.toggled(!desktopSwitch.checked)
            Switch {
                id: desktopSwitch
                anchors.verticalCenter: parent.verticalCenter
                checked: !!menu.view && menu.view.desktopSite
                onToggled: (on) => {
                    menu.view.desktopSite = on
                    menu.go(() => menu.view.reload())
                }
            }
        }
    }

    ListGroup {
        width: parent.width
        ListRow {
            title: qsTr("Settings"); icon: "settings"; chevron: false
            onClicked: menu.go(() => menu.browser.pageStack.push(Qt.resolvedUrl("SettingsPage.qml"), { browser: menu.browser }))
        }
    }
}
