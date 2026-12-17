.pragma library
.import "AppIconArtData.js" as Data

// Wild OS app icons (Icons board), for the shell and for apps (Settings'
// style previews, the Store). AppIcon.qml draws them; this builds the SVG.
//
//   has(key)                         true for: phone messages camera photos
//                                    browser mail music maps clock calendar
//                                    weather calculator notes files contacts
//                                    store settings
//   svg(key, look, shape, tint, date) the icon as SVG text
//   url(key, look, shape, tint, date) the same as a data: URL for an Image
//   tileUrl(look, shape, tint)       an empty tile, to put another app's
//                                    own icon on so it matches the set
//   maskUrl(shape, key)              the shape alone, opaque, to cut a
//                                    platform app's own tile to
//   clips(key)                       true when the art clips itself to
//                                    the tile, which Qt's SVG ignores
//
// look:  "colour" (default, the Wild set), "dark", "tinted" or "clear"
// shape: "rounded" (default, the continuous-corner squircle), "circle",
//        "squircle" or "natural"
// tint:  a color; tinted icons take its hue (the shell passes the accent)
// live:  true to leave out what the shell animates over the icon (the
//        clock's hands, the music bars, the map's dot, the temperature)
// date:  a Date for the calendar's day and the clock's hands; now if left out

// The boards' tile: a superellipse (exponent 5), the corner curving all
// the way along rather than a quarter circle on a straight edge.
var ROUNDED = (function () {
    var pts = []
    for (var i = 0; i < 96; i++) {
        var t = i / 96 * 2 * Math.PI
        var c = Math.cos(t), sn = Math.sin(t)
        var x = 32 + 28 * (c < 0 ? -1 : 1) * Math.pow(Math.abs(c), 2 / 5)
        var y = 32 + 28 * (sn < 0 ? -1 : 1) * Math.pow(Math.abs(sn), 2 / 5)
        pts.push(x.toFixed(2) + " " + y.toFixed(2))
    }
    return "M" + pts.join(" L") + "Z"
})()
var SHAPES = {
    rounded: ROUNDED,
    circle: "M32 4A28 28 0 1 1 31.99 4Z",
    squircle: "M32 4C52 4 60 12 60 32C60 52 52 60 32 60C12 60 4 52 4 32C4 12 12 4 32 4Z"
}
// The first boards' hand-drawn blobs, one of four per app.
var BLOBS = {
    A: "M32 4C48 4 60 14 60 30C60 48 49 60 31 60C14 60 4 49 4 33C4 16 16 4 32 4Z",
    B: "M30 5C45 3 59 12 60 28C61 45 52 58 35 60C18 62 5 52 4 35C3 19 14 7 30 5Z",
    C: "M34 4C50 6 61 18 59 34C57 50 46 61 30 59C14 57 3 46 5 30C7 14 19 3 34 4Z",
    D: "M28 6C42 2 58 10 60 26C62 42 54 57 38 60C22 63 6 54 4 38C2 22 14 10 28 6Z"
}
var NATURAL = {
    phone: "A", messages: "B", camera: "C", photos: "D", browser: "A", mail: "C",
    music: "B", maps: "D", calendar: "A", contacts: "A", store: "D", settings: "B",
    calculator: "B", clock: "C", files: "C", notes: "D"
}

function has(key) {
    return Data.ART.hasOwnProperty(key)
}

function shapePath(key, shape) {
    if (shape === "natural") return BLOBS[NATURAL[key] || "A"]
    return SHAPES[shape] || ROUNDED
}

function hex2(v) {
    var h = Math.round(Math.max(0, Math.min(255, v))).toString(16)
    return h.length < 2 ? "0" + h : h
}

function hueOf(tint) {
    if (!tint || tint.hslHue === undefined || tint.hslHue < 0) return -1
    return tint.hslHue
}

var DAYS = ["SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"]

// #rrggbb from hue (0 to 1), saturation and lightness.
function hsl(h, sat, l) {
    var q = l < 0.5 ? l * (1 + sat) : l + sat - l * sat
    var p = 2 * l - q
    function channel(t) {
        if (t < 0) t += 1
        if (t > 1) t -= 1
        if (t < 1 / 6) return p + (q - p) * 6 * t
        if (t < 1 / 2) return q
        if (t < 2 / 3) return p + (q - p) * (2 / 3 - t) * 6
        return p
    }
    return "#" + hex2(channel(h + 1 / 3) * 255) + hex2(channel(h) * 255) + hex2(channel(h - 1 / 3) * 255)
}

function svg(key, look, shape, tint, date, live) {
    look = look || "colour"
    var tinted = look === "tinted"
    var clear = look === "clear"
    var art = Data.ART[key][tinted ? "dark" : clear ? "colour" : look] || Data.ART[key].colour
    var tile = art.tile
    var rim = art.rim
    var rimOpacity = art.rimOpacity !== undefined ? art.rimOpacity : 1
    var glyph = live && art.base !== undefined ? art.base : art.glyph
    var d = date || new Date()
    glyph = glyph.split("{date}").join(String(d.getDate())).split("{dow}").join(DAYS[d.getDay()])
    glyph = glyph.split("{tile}").join(art.tile2 || tile)

    var tileFill = '"' + tile + '"'
    var defs = ""
    if (art.tile2) {
        defs = '<defs><linearGradient id="t" x1="0" y1="0" x2="0" y2="1">'
            + '<stop offset="0" stop-color="' + tile + '"/><stop offset="1" stop-color="' + art.tile2 + '"/>'
            + '</linearGradient></defs>'
        tileFill = '"url(#t)"'
    }
    if (clear) {
        tileFill = '"#ffffff" fill-opacity="0.18"'
        defs = ""
        rim = ""
    }
    // Tinted (the build brief): one tile tone and one glyph tone from the
    // accent, made from the Dark look; its cut-outs take the tile tone.
    if (tinted) {
        var hue = hueOf(tint)
        if (hue < 0) hue = 0.6
        var back = hsl(hue, 0.32, 0.17)
        var fore = hsl(hue, 0.9, 0.8)
        glyph = glyph.replace(/#[0-9a-fA-F]{6}/g, function (c) {
            return c.toLowerCase() === art.tile.toLowerCase() ? back : fore
        })
        tileFill = '"' + back + '"'
        rim = hsl(hue, 0.3, 0.24)
        rimOpacity = 1
    }

    var path = shapePath(key, shape)
    return '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">'
        + defs
        + '<path d="' + path + '" fill=' + tileFill + '/>'
        + glyph
        + (rim ? '<path d="' + path + '" fill="none" stroke="' + rim + '" stroke-opacity="' + rimOpacity
                 + '" stroke-width="1"/>' : "")
        + '</svg>'
}

function url(key, look, shape, tint, date, live) {
    return "data:image/svg+xml;base64," + Qt.btoa(svg(key, look, shape, tint, date, live))
}

function maskUrl(shape, key) {
    return "data:image/svg+xml;base64," + Qt.btoa(
        '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">'
        + '<path d="' + shapePath(key || "", shape) + '" fill="#ffffff"/></svg>')
}

function clips(key) {
    var art = Data.ART[key]
    if (!art) return false
    for (var look in art) {
        var a = art[look]
        if ((a.glyph && a.glyph.indexOf("clip-path") >= 0) || (a.base && a.base.indexOf("clip-path") >= 0)) return true
    }
    return false
}

function tileUrl(look, shape, tint) {
    look = look || "colour"
    var path = shapePath("", shape)
    var defs = ""
    var fill, rim = "", rimOpacity = 1
    if (look === "colour") {
        // A neutral tile in the set's manner (the Camera's greys), so
        // another app's own icon sits among ours.
        defs = '<defs><linearGradient id="t" x1="0" y1="0" x2="0" y2="1">'
            + '<stop offset="0" stop-color="#50535b"/><stop offset="1" stop-color="#33363d"/></linearGradient></defs>'
        fill = '"url(#t)"'
        rim = "#ffffff"
        rimOpacity = 0.16
    } else if (look === "clear") {
        fill = '"#ffffff" fill-opacity="0.18"'
    } else if (look === "tinted") {
        var hue = hueOf(tint)
        if (hue < 0) hue = 0.6
        fill = '"' + hsl(hue, 0.32, 0.17) + '"'
        rim = hsl(hue, 0.3, 0.24)
    } else {
        fill = '"#1b1c20"'
        rim = "#2a2c30"
    }
    return "data:image/svg+xml;base64," + Qt.btoa(
        '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">' + defs
        + '<path d="' + path + '" fill=' + fill + '/>'
        + (rim ? '<path d="' + path + '" fill="none" stroke="' + rim + '" stroke-opacity="' + rimOpacity
                 + '" stroke-width="1"/>' : "")
        + '</svg>')
}
