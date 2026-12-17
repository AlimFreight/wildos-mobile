import QtQuick
import Wild.Ui

// The video's own subtitles from YouTube, shown when Settings > Accessibility
// > Captions is on (Theme.captions), at its size. The phone's language is
// preferred, a person's track over a generated one; then English.
Item {
    id: caps

    property var tracks: []
    property real position: 0
    property var cues: []
    property string text: ""
    property string loadedUrl: ""

    function pick() {
        if (!tracks || tracks.length === 0) return null
        const lang = Qt.locale().name.split("_")[0]
        const by = (l, auto) => tracks.find(t => t.lang.split("-")[0] === l && !!t.auto === auto)
        return by(lang, false) || by(lang, true) || by("en", false) || by("en", true) || tracks[0]
    }

    function seconds(t) {
        const p = t.split(":")
        let s = 0
        for (const v of p) s = s * 60 + parseFloat(v)
        return s
    }

    // WebVTT: "start --> end" then its lines, up to a blank line. Generated
    // tracks carry word timings in tags, which are dropped.
    function parse(vtt) {
        const out = []
        const blocks = vtt.replace(/\r/g, "").split(/\n\n+/)
        for (const b of blocks) {
            const lines = b.split("\n")
            const i = lines.findIndex(l => l.indexOf("-->") >= 0)
            if (i < 0) continue
            const m = lines[i].match(/([0-9:.]+)\s+-->\s+([0-9:.]+)/)
            if (!m) continue
            const words = lines.slice(i + 1).map(l => l.replace(/<[^>]*>/g, "").trim()).filter(l => l.length > 0)
            if (words.length === 0) continue
            out.push({ from: seconds(m[1]) * 1000, to: seconds(m[2]) * 1000, text: words.join("\n") })
        }
        return out
    }

    function load() {
        cues = []
        text = ""
        const t = Theme.captions ? pick() : null
        if (!t) { loadedUrl = ""; return }
        const url = t.url + (t.url.indexOf("fmt=") < 0 ? "&fmt=vtt" : "")
        if (url === loadedUrl) return
        loadedUrl = url
        const xhr = new XMLHttpRequest()
        xhr.onreadystatechange = () => {
            if (xhr.readyState !== XMLHttpRequest.DONE || caps.loadedUrl !== url) return
            if (xhr.status === 200) caps.cues = caps.parse(xhr.responseText)
        }
        xhr.open("GET", url)
        xhr.send()
    }

    onTracksChanged: { loadedUrl = ""; load() }
    Connections {
        target: Theme
        function onCaptionsChanged() { caps.loadedUrl = ""; caps.load() }
    }
    onPositionChanged: {
        let now = ""
        // Generated tracks overlap: the latest cue that has started wins.
        for (let i = cues.length - 1; i >= 0; i--) {
            if (cues[i].from <= position && position < cues[i].to) { now = cues[i].text; break }
        }
        if (now !== text) text = now
    }

    Rectangle {
        visible: caps.text.length > 0 && Theme.captions
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(12)
        width: Math.min(label.implicitWidth + Theme.u(16), caps.width - Theme.u(24))
        height: label.implicitHeight + Theme.u(8)
        radius: Theme.u(6)
        color: Qt.rgba(0, 0, 0, 0.72)
        Text {
            id: label
            anchors.centerIn: parent
            width: Math.min(implicitWidth, caps.width - Theme.u(40))
            text: caps.text
            color: "white"
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15) * Theme.captionScale
        }
    }
}
