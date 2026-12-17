// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// A new tab (Browser board, New tab): Shortcuts, the bookmarks four to a
// row as a letter tile in a 60 point #1a1d23 square, and
// Continue where you left off, the last pages visited as rows. Nothing to
// show leaves the section out; a private tab keeps no history to show.
Flickable {
    id: home
    property bool privateMode: false
    signal opened(string url)
    signal allTabs()

    contentHeight: column.height + Theme.u(40)
    // The blank page under it would otherwise hold the focus and ask for
    // the keyboard.
    onVisibleChanged: if (visible) {
        forceActiveFocus()
        Qt.inputMethod.hide()
    }
    clip: true

    function shortName(host, title) {
        const name = host.replace(/^www\./, "").split(".")[0]
        return name.length > 0 ? name.charAt(0).toUpperCase() + name.slice(1) : title
    }

    // The board's ground, over the blank web page under it.
    Rectangle {
        parent: home
        anchors.fill: parent
        z: -1
        color: home.privateMode ? "#1c1608" : "#0c0e12"
    }

    BookmarksHistoryModel { id: bookmarks; bookmarks: true; limit: 8 }
    BookmarksHistoryModel { id: recent; history: true; limit: 3 }

    Column {
        id: column
        x: Theme.u(16)
        y: Theme.u(34)
        width: parent.width - 2 * x

        Label {
            visible: bookmarks.count > 0
            x: Theme.u(4)
            text: qsTr("Shortcuts")
            size: 15
            weight: 600
            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
        }
        Item { visible: bookmarks.count > 0; width: 1; height: Theme.u(14) }
        Grid {
            visible: bookmarks.count > 0
            width: parent.width
            columns: 4
            rowSpacing: Theme.u(18)
            Repeater {
                model: bookmarks
                delegate: Item {
                    id: shortcut
                    required property string url
                    required property string title
                    readonly property string host: Web.displayHost(url)
                    width: column.width / 4
                    height: Theme.u(60 + 8) + name.height
                    Accessible.role: Accessible.Link
                    Accessible.name: title
                    Rectangle {
                        id: tile
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.u(60)
                        height: width
                        radius: Theme.u(16)
                        color: "#1a1d23"
                        LetterTile {
                            anchors.centerIn: parent
                            host: shortcut.host
                        }
                    }
                    Label {
                        id: name
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: tile.bottom
                        anchors.topMargin: Theme.u(8)
                        width: parent.width - Theme.u(4)
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: home.shortName(shortcut.host, shortcut.title)
                        size: 13
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: Theme.u(16)
                        onClicked: home.opened(shortcut.url)
                    }
                }
            }
        }

        Item { visible: !home.privateMode && recent.count > 0; width: 1; height: Theme.u(bookmarks.count > 0 ? 34 : 0) }
        Item {
            visible: !home.privateMode && recent.count > 0
            width: parent.width
            height: Theme.u(30)
            Label {
                x: Theme.u(4)
                text: qsTr("Continue where you left off")
                size: 15
                weight: 600
                color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
            }
            Label {
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(4)
                text: qsTr("All tabs")
                size: 15
                weight: 600
                color: "#b9cfff"
                Pressable {
                    anchors.fill: parent
                    anchors.margins: -Theme.u(8)
                    onClicked: home.allTabs()
                }
            }
        }
        Item { visible: !home.privateMode && recent.count > 0; width: 1; height: Theme.u(12) }
        Column {
            visible: !home.privateMode && recent.count > 0
            width: parent.width
            spacing: Theme.u(3)
            Repeater {
                model: recent
                delegate: Rectangle {
                    id: row
                    required property string url
                    required property string title
                    required property int index
                    readonly property string host: Web.displayHost(url)
                    width: parent.width
                    height: Math.max(Theme.u(64), texts.height + Theme.u(20))
                    color: "#1a1d23"
                    topLeftRadius: Theme.u(index === 0 ? 16 : 4)
                    topRightRadius: Theme.u(index === 0 ? 16 : 4)
                    bottomLeftRadius: Theme.u(index === recent.count - 1 ? 16 : 4)
                    bottomRightRadius: Theme.u(index === recent.count - 1 ? 16 : 4)
                    LetterTile {
                        x: Theme.u(16)
                        anchors.verticalCenter: parent.verticalCenter
                        host: row.host
                        size: 28
                        letterSize: 14
                    }
                    Column {
                        id: texts
                        x: Theme.u(58)
                        width: parent.width - x - Theme.u(18)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.u(2)
                        Label {
                            width: parent.width
                            text: row.title.length > 0 ? row.title : row.host
                            size: 17
                            weight: 500
                            elide: Text.ElideRight
                        }
                        Label {
                            width: parent.width
                            text: row.host
                            size: 14
                            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62)
                            elide: Text.ElideRight
                        }
                    }
                    Pressable {
                        anchors.fill: parent
                        onClicked: home.opened(row.url)
                    }
                }
            }
        }
    }
}
