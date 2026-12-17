// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// One tab as a card (Browser board, Tabs): #1a1d23 with 16 corners, a 38
// point row with the site's letter, the title and a close button, and the
// page's picture under it with 10 corners, inset 4. The current tab has a 2
// point ring in the accent. Flick it sideways to close it too.
Item {
    id: card
    required property int index
    required property url pageurl
    required property string savedTitle
    required property string thumbnail
    property bool current: false
    property bool privateTab: false
    signal picked()
    signal closeRequested()

    readonly property string host: Web.displayHost(pageurl)
    // A tab on the new tab page: its snapshot would be the empty web page.
    readonly property bool blank: pageurl.toString() === "" || pageurl.toString() === "about:blank"

    Rectangle {
        id: body
        width: parent.width
        height: parent.height
        radius: Theme.u(16)
        color: "#1a1d23"
        opacity: 1 - Math.min(1, Math.abs(x) / width) * 0.8
        border.color: card.current ? "#8fb4ff" : "transparent"
        border.width: card.current ? Theme.u(2) : 0

        Item {
            id: head
            width: parent.width
            height: Theme.u(38)
            LetterTile {
                x: Theme.u(10)
                anchors.verticalCenter: parent.verticalCenter
                visible: card.host.length > 0
                host: card.host
                size: 18
                letterSize: 10
            }
            Label {
                x: Theme.u(card.host.length > 0 ? 36 : 10)
                width: parent.width - x - Theme.u(38)
                anchors.verticalCenter: parent.verticalCenter
                text: card.blank ? qsTr("New tab") : card.savedTitle || card.host || qsTr("New tab")
                size: 13
                weight: 500
                elide: Text.ElideRight
            }
            Item {
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(4)
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(30)
                height: width
                Icon { anchors.centerIn: parent; path: "M6 6l12 12M18 6L6 18"; size: 18; color: Qt.rgba(1, 1, 1, 0.7) }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.u(7)
                    onClicked: card.closeRequested()
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close tab")
                }
            }
        }

        Rectangle {
            x: Theme.u(4)
            y: head.height
            width: parent.width - 2 * x
            height: parent.height - y - Theme.u(4)
            radius: Theme.u(10)
            color: card.privateTab ? "#1c1608" : "#0c0e12"
            clip: true
            RoundedImage {
                anchors.fill: parent
                radius: parent.radius
                source: card.blank ? "" : card.thumbnail
                visible: status === Image.Ready
            }
            Label {
                anchors.centerIn: parent
                visible: card.blank || card.thumbnail.length === 0
                width: parent.width - Theme.u(24)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: card.host.length > 0 ? card.host : qsTr("New tab")
                color: Theme.textSecondary
                size: 14
            }
        }

        DragHandler {
            id: swipe
            target: body
            yAxis.enabled: false
            onActiveChanged: {
                if (!active) {
                    if (Math.abs(body.x) > body.width * 0.4) {
                        card.closeRequested()
                    } else {
                        back.restart()
                    }
                }
            }
        }
        NumberAnimation {
            id: back
            target: body
            property: "x"
            to: 0
            duration: Theme.moveMs
            easing.type: Easing.Bezier
            easing.bezierCurve: Theme.curve
        }
        TapHandler {
            onTapped: card.picked()
        }
    }
}
