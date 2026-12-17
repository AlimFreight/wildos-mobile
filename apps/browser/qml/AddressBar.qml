// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// The address bar, under the status bar (Browser board, Page): one 48 point
// field with 14 point corners on #1a1d23, 6 above, 12 at the sides and 8
// below on #0c0e12. Left, the site's information (its shield); in the
// middle the host in white and the rest of the address dimmed; right,
// reload, or stop while loading. A tap edits the address.
Item {
    id: bar
    property url url
    property real progress: 0
    property bool loading: false
    property bool privateMode: false
    property bool editing: input.activeFocus
    property alias text: input.text
    readonly property string host: Web.displayHost(url)
    readonly property bool blank: url.toString() === "" || url.toString() === "about:blank"
    // The address after the host, dimmed as the board draws it.
    readonly property string rest: {
        if (blank) return ""
        const u = url.toString().replace(/^[a-z]+:\/\//, "")
        const slash = u.indexOf("/")
        const tail = slash >= 0 ? u.slice(slash) : ""
        return tail === "/" ? "" : tail
    }

    signal submitted(string text)
    signal shieldClicked()
    signal reloadClicked()
    signal stopClicked()

    implicitHeight: Theme.u(6 + 48 + 8)

    function edit() {
        input.text = blank ? "" : url.toString()
        input.forceActiveFocus()
        input.selectAll()
        Qt.inputMethod.show()
    }
    function cancel() {
        input.focus = false
        Qt.inputMethod.hide()
    }

    Rectangle {
        anchors.fill: parent
        color: bar.privateMode ? "#1c1608" : "#0c0e12"
    }

    Rectangle {
        id: field
        x: Theme.u(12)
        y: Theme.u(6)
        width: parent.width - 2 * x
        height: Theme.u(48)
        radius: Theme.u(14)
        color: "#1a1d23"
        border.color: bar.editing ? Theme.selection : "transparent"
        border.width: bar.editing ? 1 : 0
        clip: true

        // Site information: the shield sheet. Its own 40 point square.
        Rectangle {
            id: siteInfo
            visible: !bar.editing && !bar.blank
            x: Theme.u(4)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(40)
            height: width
            radius: Theme.u(10)
            color: Qt.rgba(1, 1, 1, 0.06)
            Icon {
                anchors.centerIn: parent
                path: "M4 7h9M17 7h3M4 17h3M11 17h9M13 4.5h4v5h-4zM7 14.5h4v5H7z"
                size: 18
                color: bar.privateMode ? Theme.privacyOn : "#ffffff"
            }
            Pressable {
                anchors.fill: parent
                radius: parent.radius
                onClicked: bar.shieldClicked()
                Accessible.name: qsTr("Site information")
            }
        }

        // Before an address: the search glass and the prompt (New tab board).
        Row {
            visible: !bar.editing && bar.blank
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(12)
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                path: "M11 4a7 7 0 1 1 0 14 7 7 0 0 1 0-14zM21 21l-4.3-4.3"
                size: 22
                color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search or type web address")
                size: 16
                color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
            }
        }

        // The address: the host, then the rest dimmed, centred between the
        // two buttons and cut short at the end.
        Text {
            visible: !bar.editing && !bar.blank
            anchors.left: siteInfo.right
            anchors.right: reload.left
            anchors.leftMargin: Theme.u(4)
            anchors.rightMargin: Theme.u(4)
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            textFormat: Text.StyledText
            text: "<font color='#ffffff'>" + bar.host + "</font><font color='#73e8ecf8'>" + bar.rest.replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</font>"
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
        }

        Item {
            id: reload
            visible: !bar.editing && !bar.blank
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(4)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(40)
            height: width
            Icon {
                anchors.centerIn: parent
                path: bar.loading ? "M6 6l12 12M18 6L6 18" : "M20 12a8 8 0 1 1-2.4-5.7M20 4v5h-5"
                size: 22
                color: "#ffffff"
            }
            Pressable {
                anchors.fill: parent
                radius: Theme.u(10)
                onClicked: bar.loading ? bar.stopClicked() : bar.reloadClicked()
                Accessible.name: bar.loading ? qsTr("Stop") : qsTr("Reload")
            }
        }

        TextInput {
            id: input
            visible: bar.editing
            anchors.left: parent.left
            anchors.right: clear.left
            anchors.leftMargin: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
            color: Theme.textPrimary
            selectionColor: Theme.selection
            selectedTextColor: Theme.accentInk
            clip: true
            // The keyboard's URL layout: no capitals, no corrections, and
            // the "." and "/" keys in reach.
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            Label {
                visible: input.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search or type web address")
                color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
                size: 16
            }
            onAccepted: {
                bar.submitted(text)
                bar.cancel()
            }
            TextSelection {}
        }
        Item {
            id: clear
            visible: bar.editing
            anchors.right: parent.right
            width: visible ? Theme.u(44) : 0
            height: parent.height
            Icon { anchors.centerIn: parent; name: "close"; size: 18; color: Theme.textSecondary }
            Pressable {
                anchors.fill: parent
                onClicked: input.text.length > 0 ? input.clear() : bar.cancel()
                Accessible.name: input.text.length > 0 ? qsTr("Clear") : qsTr("Cancel")
            }
        }

        // The whole field edits the address; the two buttons sit above it.
        Pressable {
            anchors.fill: parent
            z: -1
            enabled: !bar.editing
            radius: parent.radius
            onClicked: bar.edit()
            Accessible.name: qsTr("Address, %1").arg(bar.host)
        }

        // Load progress along the bottom of the field.
        Rectangle {
            visible: bar.loading && !bar.editing
            anchors.bottom: parent.bottom
            height: Theme.u(2)
            width: parent.width * Math.max(0.05, bar.progress / 100)
            color: Theme.accent
            Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        }
    }
}
