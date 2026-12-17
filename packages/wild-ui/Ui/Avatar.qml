import QtQuick

// A person's initial on a round, flat, muted colour (the brief's avatar
// tones; no gradients). The colour comes from the name, so the same person
// keeps it in every app; set tone to choose one (0 to 3).
Item {
    id: avatar
    property string name
    property real size: 58
    property int tone: -1
    property real textSize: Math.round(size * 0.4)
    property int textWeight: 700

    readonly property var tones: ["#b8645f", "#5867b8", "#3a8c80", "#b98638"]
    readonly property int toneIndex: {
        if (tone >= 0) return tone % tones.length
        let h = 0
        for (let i = 0; i < name.length; i++) h = (h * 31 + name.charCodeAt(i)) >>> 0
        return h % tones.length
    }
    readonly property string initial: {
        const t = name.trim()
        if (t.length === 0) return ""
        const c = t.charAt(0)
        return /[0-9+#*]/.test(c) ? "#" : c.toUpperCase()
    }

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: avatar.tones[avatar.toneIndex]
    }

    Label {
        anchors.centerIn: parent
        text: avatar.initial
        size: avatar.textSize
        weight: avatar.textWeight
        // Initials stay the same size whatever the text size setting.
        font.pixelSize: Theme.u(avatar.textSize)
    }
}
