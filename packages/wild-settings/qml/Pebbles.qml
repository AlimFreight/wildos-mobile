pragma Singleton
import QtQuick

// The eight sample apps the style boards preview (Style.dc.html), with the
// colours each icon look gives them. Paths are on the 64 unit icon grid.
QtObject {
    function circle(cx, cy, r) {
        return "M" + (cx - r) + " " + cy + "a" + r + " " + r + " 0 1 0 " + (2 * r) + " 0a" + r + " " + r + " 0 1 0 " + (-2 * r) + " 0z"
    }

    readonly property var shapes: ({
        circle: "M32 4A28 28 0 1 1 31.99 4Z",
        squircle: "M32 4C52 4 60 12 60 32C60 52 52 60 32 60C12 60 4 52 4 32C4 12 12 4 32 4Z",
        rounded: "M19 4H45A15 15 0 0 1 60 19V45A15 15 0 0 1 45 60H19A15 15 0 0 1 4 45V19A15 15 0 0 1 19 4Z"
    })

    readonly property var order: ["phone", "messages", "camera", "photos", "browser", "mail", "music", "maps"]
    readonly property var names: ({ phone: qsTr("Phone"), messages: qsTr("Messages"), camera: qsTr("Camera"), photos: qsTr("Photos"),
                                    browser: qsTr("Browser"), mail: qsTr("Mail"), music: qsTr("Music"), maps: qsTr("Maps") })

    // Each glyph layer: d, fill or stroke ("fg", "ac"), width, opacity,
    // and an optional transform (tx, ty, s) for paths drawn on a 24 grid.
    readonly property var apps: ({
        phone: { c: "#2bb274", ac: "#0d8a55", d: "M32 4C48 4 60 14 60 30C60 48 49 60 31 60C14 60 4 49 4 33C4 16 16 4 32 4Z",
                 layers: [{ d: "M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z", fill: "fg", tx: 17, ty: 17, s: 1.25 }] },
        messages: { c: "#4d7fe7", ac: "#2f5fe0", d: "M30 5C45 3 59 12 60 28C61 45 52 58 35 60C18 62 5 52 4 35C3 19 14 7 30 5Z",
                    layers: [{ d: "M18 23a5 5 0 0 1 5-5h18a5 5 0 0 1 5 5v12a5 5 0 0 1-5 5H29l-8 6v-6.4A5 5 0 0 1 18 35z", fill: "fg" },
                             { d: circle(25, 29, 2.2) + circle(32, 29, 2.2) + circle(39, 29, 2.2), fill: "ac" }] },
        camera: { c: "#353a49", ac: "#7fc3ff", d: "M34 4C50 6 61 18 59 34C57 50 46 61 30 59C14 57 3 46 5 30C7 14 19 3 34 4Z",
                  layers: [{ d: circle(32, 32, 14), stroke: "fg", w: 3.5 },
                           { d: circle(32, 32, 7), fill: "fg", o: 0.75 },
                           { d: circle(46, 18, 2.6), fill: "fg" }] },
        photos: { c: "#ff8281", ac: "#ff8281", d: "M28 6C42 2 58 10 60 26C62 42 54 57 38 60C22 63 6 54 4 38C2 22 14 10 28 6Z",
                  layers: [{ d: "M16 44 L27 29 L34 37 L39 31 L48 44 Z", fill: "fg" }, { d: circle(41, 21, 5), fill: "fg" }] },
        browser: { c: "#369bde", ac: "#1d63d0", d: "M32 4C48 4 60 14 60 30C60 48 49 60 31 60C14 60 4 49 4 33C4 16 16 4 32 4Z",
                   layers: [{ d: circle(32, 32, 14.5), stroke: "fg", w: 3.2 },
                            { d: "M40 24 L35.5 35.5 L24 40 L28.5 28.5 Z", fill: "fg" },
                            { d: circle(32, 32, 2), fill: "ac" }] },
        mail: { c: "#f7a442", ac: "#f08a24", d: "M34 4C50 6 61 18 59 34C57 50 46 61 30 59C14 57 3 46 5 30C7 14 19 3 34 4Z",
                layers: [{ d: "M20 21h24a4 4 0 0 1 4 4v15a4 4 0 0 1 -4 4h-24a4 4 0 0 1 -4 -4v-15a4 4 0 0 1 4 -4z", fill: "fg" },
                         { d: "M18 23.5 L32 34 L46 23.5", stroke: "ac", w: 2.8 }] },
        music: { c: "#8c60e5", ac: "#8c60e5", d: "M30 5C45 3 59 12 60 28C61 45 52 58 35 60C18 62 5 52 4 35C3 19 14 7 30 5Z",
                 layers: [{ d: "M27 42 V22.5 L44 19 V38", stroke: "fg", w: 3.6 },
                          { d: circle(23.5, 42, 5) + circle(40.5, 38, 5), fill: "fg" }] },
        maps: { c: "#5dc06d", ac: "#25a463", d: "M28 6C42 2 58 10 60 26C62 42 54 57 38 60C22 63 6 54 4 38C2 22 14 10 28 6Z",
                layers: [{ d: "M32 49 C32 49 19 37.5 19 28.5 A13 13 0 0 1 45 28.5 C45 37.5 32 49 32 49 Z", fill: "fg" },
                         { d: circle(32, 28.5, 5), fill: "ac" }] }
    })

    function mixWhite(hex, t) {
        const c = Qt.color(hex)
        return Qt.rgba(c.r + (1 - c.r) * t, c.g + (1 - c.g) * t, c.b + (1 - c.b) * t, 1)
    }

    // Colours for one app in one look, as iconSet() in the boards.
    function colours(key, look, hue) {
        const a = apps[key]
        if (look === "dark") return { bg: "#16171a", fg: mixWhite(a.c, 0.25), ac: "#16171a" }
        if (look === "tinted") {
            const bg = Qt.hsla(hue / 360, 0.32, 0.17, 1)
            return { bg: bg, fg: Qt.hsla(hue / 360, 0.9, 0.8, 1), ac: bg }
        }
        return { bg: a.c, fg: "#ffffff", ac: a.ac }
    }

    function shapePath(key, shape) {
        // "natural" is the first boards' hand-drawn blob, as Wild.Ui's AppIcon draws it.
        if (shape === "natural") return apps.messages.d
        return shapes[shape] !== undefined ? shapes[shape] : shapes.rounded
    }

    // The hue of a tint colour, for the tint slider.
    function hueOf(colour) {
        const h = Qt.color(colour).hslHue
        return h < 0 ? 22 : Math.round(h * 360)
    }
}
