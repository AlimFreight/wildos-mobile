// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui

// A site as the Browser boards draw it without its icon: the first letter of
// its name on a muted colour, the same colour for a host every time.
Rectangle {
    id: tile
    property string host
    property real size: 30
    property real letterSize: 16

    readonly property var tones: ["#5a8fb8", "#8a8f9a", "#5b8758", "#a8904a", "#4d8a86", "#6e60a0", "#b8665a", "#3f7ea6"]
    readonly property string name: host.replace(/^www\./, "")

    width: Theme.u(size)
    height: width
    radius: Theme.u(size * 0.27)
    color: {
        let h = 0
        for (let i = 0; i < name.length; i++) h = (h * 31 + name.charCodeAt(i)) >>> 0
        return tones[h % tones.length]
    }
    Label {
        anchors.centerIn: parent
        text: tile.name.length > 0 ? tile.name.charAt(0).toUpperCase() : "?"
        size: tile.letterSize
        weight: 700
        color: "#fbf7f0"
    }
}
