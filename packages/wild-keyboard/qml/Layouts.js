.pragma library

// Key geometry in design points on the 390 wide canvas, measured from the
// Conversation board (v4): an 8 point top pad, the 40 point tools row and
// its 1 point rule, 10 points to the keys, rows of 44 point keys 10 apart
// with 5 between keys, 6 points under the last row and the home
// indicator's 29 below.

var panelPad = 4
var contentWidth = 382
var barTop = 8
var barHeight = 41
var keysTop = barTop + barHeight + 10
var keyHeight = 44
var rowPitch = 54
var gap = 5
var letterWidth = 33
var sideKeyWidth = 44
var sideSpacer = 6
var panelHeight = keysTop + 3 * rowPitch + keyHeight + 6 + 10 + 19

var letterRows = {
    en: ["qwertyuiop", "asdfghjkl", "zxcvbnm"],
    de: ["qwertzuiopü", "asdfghjklöä", "yxcvbnm"],
    fr: ["azertyuiop", "qsdfghjklm", "wxcvbn"],
    es: ["qwertyuiop", "asdfghjklñ", "zxcvbnm"],
    it: ["qwertyuiop", "asdfghjkl", "zxcvbnm"],
    pt: ["qwertyuiop", "asdfghjklç", "zxcvbnm"]
}

// Held letters offer these, nearest first.
var accents = {
    a: "àáâäæãåā", c: "çćč", e: "éèêëēėę", i: "îïíīįì", l: "ł", n: "ñń",
    o: "ôöòóœøōõ", s: "ßśš", u: "ûüùúū", y: "ÿ", z: "žźż",
    "0": "°", "?": "¿", "!": "¡", ".": "…", "&": "§", "%": "‰",
    "'": "‘’`", "\"": "“”„«»", "$": "¢₩₹", "£": "¢₩₹", "€": "¢₩₹"
}

function rowsFor(layout) {
    return letterRows[layout] || letterRows.en
}

function charKey(x, y, w, ch) {
    return { x: x, y: y, w: w, h: keyHeight, kind: "char", value: ch, label: ch,
             alts: accents[ch] ? Array.from(accents[ch]) : [], shadow: true }
}

function fnKey(x, y, w, kind, label, value) {
    return { x: x, y: y, w: w, h: keyHeight, kind: kind, value: value || "", label: label || "",
             alts: [], shadow: false }
}

// A row of character keys centred in the panel, or in [left, right].
function charRow(chars, y, left, right, width) {
    var n = chars.length
    var w = width || Math.min(letterWidth, (right - left - (n - 1) * gap) / n)
    var total = n * w + (n - 1) * gap
    var x = left + (right - left - total) / 2
    var keys = []
    for (var i = 0; i < n; ++i)
        keys.push(charKey(x + i * (w + gap), y, w, chars[i]))
    return keys
}

function rowY(i) {
    return keysTop + i * rowPitch
}

// The bottom row: page switch (56), emoji (44), space (148), full stop
// (40) and return (76). An address field trades the emoji key for "@" or
// "/" to go with the full stop.
function bottomRow(pageKey, pageLabel, purpose) {
    var y = rowY(3)
    var widths = [56, 44, 148, 40, 76]
    var total = widths.reduce(function (a, b) { return a + b }, 0) + 4 * gap
    var x = panelPad + (contentWidth - total) / 2
    var keys = [fnKey(x, y, widths[0], "page", pageLabel, pageKey)]
    x += widths[0] + gap
    if (purpose === "email" || purpose === "url") {
        keys.push(charKey(x, y, widths[1], purpose === "email" ? "@" : "/"))
        keys[keys.length - 1].shadow = false
    } else {
        var emoji = fnKey(x, y, widths[1], "page", "", "emoji")
        emoji.icon = "emoji"
        keys.push(emoji)
    }
    x += widths[1] + gap
    if (purpose === "url") {
        // Addresses have no spaces: the space bar's place types ".com".
        keys.push(charKey(x, y, widths[2], ".com"))
        keys[keys.length - 1].alts = [".co.uk", ".org", ".net", ".uk"]
        keys[keys.length - 1].shadow = false
    } else {
        keys.push(fnKey(x, y, widths[2], "space", "space"))
    }
    x += widths[2] + gap
    keys.push(charKey(x, y, widths[3], "."))
    keys[keys.length - 1].shadow = false
    if (purpose === "email")
        keys[keys.length - 1].alts = [".com", ".co.uk", ".org", ".net"]
    x += widths[3] + gap
    keys.push(fnKey(x, y, widths[4], "return", "return"))
    return keys
}

// Third row: a key at each end (shift or a page switch, and backspace)
// and the characters centred between them, as on the board.
function thirdRow(leftKey, chars, charWidth) {
    var y = rowY(2)
    var left = panelPad + (contentWidth - (2 * sideKeyWidth + 4 * gap + 2 * sideSpacer + 7 * letterWidth + 6 * gap)) / 2
    var right = 390 - left
    var keys = [leftKey]
    leftKey.x = left
    leftKey.y = y
    var inner = left + sideKeyWidth + 2 * gap + sideSpacer
    var innerRight = right - sideKeyWidth - 2 * gap - sideSpacer
    keys = keys.concat(charRow(chars, y, inner, innerRight, charWidth))
    keys.push(fnKey(right - sideKeyWidth, y, sideKeyWidth, "backspace"))
    return keys
}

// page: "letters", "numbers" or "symbols". purpose: "", "email" or "url".
// Number pad (digits, numbers, PINs) and dial pad (phone numbers): three
// wide keys a row, in the letter rows' places. Dial pad keys carry their
// letters, as a phone's do.
function padRows(page, purpose) {
    var w = (contentWidth - 2 * gap) / 3
    var letters = ["", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ"]
    var keys = []
    for (var r = 0; r < 3; ++r) {
        for (var c = 0; c < 3; ++c) {
            var n = String(r * 3 + c + 1)
            var k = charKey(panelPad + c * (w + gap), rowY(r), w, n)
            k.alts = []
            if (page === "dialpad")
                k.sub = letters[r * 3 + c]
            keys.push(k)
        }
    }
    var y = rowY(3)
    var first
    if (page === "dialpad") {
        first = charKey(panelPad, y, w, "+")
        first.alts = ["*", "#", ",", ";"]
        first.label = "+ * #"
    } else if (purpose === "number") {
        first = charKey(panelPad, y, w, ".")
        first.alts = [",", "-"]
    } else {
        first = fnKey(panelPad, y, w, "return", "return")
    }
    first.shadow = false
    keys.push(first)
    var zero = charKey(panelPad + w + gap, y, w, "0")
    zero.alts = []
    if (page === "dialpad")
        zero.sub = "+"
    keys.push(zero)
    keys.push(fnKey(panelPad + 2 * (w + gap), y, w, "backspace"))
    return keys
}

function build(page, layout, currency, purpose) {
    var keys = []
    var full = [panelPad, panelPad + contentWidth]
    if (page === "numpad" || page === "dialpad") {
        keys = padRows(page, purpose)
    } else if (page === "letters") {
        var rows = rowsFor(layout)
        keys = keys.concat(charRow(rows[0], rowY(0), full[0], full[1]))
        keys = keys.concat(charRow(rows[1], rowY(1), full[0], full[1]))
        keys = keys.concat(thirdRow(fnKey(0, 0, sideKeyWidth, "shift"), rows[2]))
        keys = keys.concat(bottomRow("numbers", "123", purpose))
    } else if (page === "numbers") {
        keys = keys.concat(charRow("1234567890", rowY(0), full[0], full[1]))
        keys = keys.concat(charRow(["-", "/", ":", ";", "(", ")", currency, "&", "@", "\""], rowY(1), full[0], full[1]))
        keys = keys.concat(thirdRow(fnKey(0, 0, sideKeyWidth, "page", "#+=", "symbols"),
                                    [".", ",", "?", "!", "'"], 48.2))
        keys = keys.concat(bottomRow("letters", "ABC", purpose))
    } else {
        var money = ["€", "$", "£", "¥"].filter(function (c) { return c !== currency })
        keys = keys.concat(charRow(["[", "]", "{", "}", "#", "%", "^", "*", "+", "="], rowY(0), full[0], full[1]))
        keys = keys.concat(charRow(["_", "\\", "|", "~", "<", ">"].concat(money).concat(["•"]), rowY(1), full[0], full[1]))
        keys = keys.concat(thirdRow(fnKey(0, 0, sideKeyWidth, "page", "123", "numbers"),
                                    [".", ",", "?", "!", "'"], 48.2))
        keys = keys.concat(bottomRow("letters", "ABC", purpose))
    }
    for (var i = 0; i < keys.length; ++i)
        keys[i].id = page + ":" + i
    return keys
}

// The key under a point (design points), or null. Each key owns half the
// gap around it, and the outermost keys reach the panel's edges, so every
// touch on the keys lands somewhere.
function keyAt(keys, x, y) {
    var best = null
    var bestDistance = 1e9
    for (var i = 0; i < keys.length; ++i) {
        var k = keys[i]
        var half = (rowPitch - keyHeight) / 2
        var lastRow = k.y >= rowY(3) - 0.01
        if (y < k.y - half || (!lastRow && y > k.y + keyHeight + half))
            continue
        var dx = x < k.x ? k.x - x : x > k.x + k.w ? x - (k.x + k.w) : 0
        if (dx < bestDistance) {
            bestDistance = dx
            best = k
        }
    }
    return best
}
