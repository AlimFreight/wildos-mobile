import QtQuick
import Wild.Ui

// Terminal's own keyboard, as the Session board draws it: a number row,
// the letters, Shift and Delete, and . space _ Enter. Shift turns the
// number row into ! @ # and so on; double tap it to keep capitals. Held
// letters give the symbols the board has no room for, in the places phone
// keyboards put them (q %, w ^, t [, a @, k ( ...).
Rectangle {
    id: kb
    signal typed(string text)
    signal pressed(string key)

    property int shift: 0 // 0 off, 1 next character, 2 kept
    property real lastShift: 0

    readonly property var shifted: ({"1": "!", "2": "@", "3": "#", "4": "$", "5": "%", "6": "^", "7": "&",
                                     "8": "*", "9": "(", "0": ")", ".": ",", "_": "="})
    readonly property var held: ({
        "q": ["%"], "w": ["^"], "e": ["~"], "r": ["|"], "t": ["[", "{"], "y": ["]", "}"], "u": ["<"],
        "i": [">"], "o": ["{"], "p": ["}"], "a": ["@"], "s": ["#"], "d": ["&"], "f": ["*"], "g": ["-"],
        "h": ["+"], "j": ["="], "k": ["("], "l": [")"], "z": ["_"], "x": ["$"], "c": ["\""], "v": ["'"],
        "b": [":"], "n": [";"], "m": ["/"],
        ".": [",", "?", "!", ":", ";", "\\", "`"], "_": ["=", "+", "*", "&", "%"],
        "1": ["!"], "2": ["@"], "3": ["#"], "4": ["$"], "5": ["%"], "6": ["^"], "7": ["&"], "8": ["*"],
        "9": ["(", "[", "{"], "0": [")", "]", "}"]
    })

    function shown(ch) {
        if (shift === 0) return ch
        if (shifted[ch] !== undefined) return shifted[ch]
        return ch.toUpperCase()
    }
    function type(ch) {
        typed(shown(ch))
        if (shift === 1) shift = 0
    }

    color: TermColours.keyboard
    implicitHeight: column.height + Theme.u(8 + 26)

    readonly property real gap: Theme.u(5)
    readonly property real keyHeight: Theme.u(42)

    component Letters: Row {
        id: letterRow
        property string keys
        property real pad: 0
        property real size: 18
        x: pad
        width: column.width - 2 * pad
        spacing: kb.gap
        readonly property real cell: (width - (keys.length - 1) * kb.gap) / keys.length
        Repeater {
            model: letterRow.keys.split("")
            TermKey {
                required property string modelData
                width: letterRow.cell
                height: kb.keyHeight
                label: kb.shown(modelData)
                fontSize: letterRow.size
                alternatives: kb.held[modelData] || []
                onTapped: kb.type(modelData)
                onChose: (t) => { kb.typed(t); if (kb.shift === 1) kb.shift = 0 }
            }
        }
    }

    Column {
        id: column
        x: Theme.u(4)
        y: Theme.u(8)
        width: parent.width - Theme.u(8)
        spacing: Theme.u(8)

        Letters { keys: "1234567890"; size: 16 }
        Letters { keys: "qwertyuiop" }
        Letters { keys: "asdfghjkl"; pad: Theme.u(16) }

        Row {
            id: fourth
            width: column.width
            spacing: kb.gap
            // Shift and Delete are one and a half keys wide.
            readonly property real cell: (width - 8 * kb.gap) / 10
            TermKey {
                width: fourth.cell * 1.5
                height: kb.keyHeight
                fill: kb.shift > 0 ? TermColours.shiftOn : TermColours.fn
                ink: kb.shift > 0 ? TermColours.shiftOnInk : TermColours.ink
                iconPath: kb.shift === 2 ? "M12 4l8 8h-4.5v7h-7v-7H4zM7 22h10" : "M12 4l8 8h-4.5v7h-7v-7H4z"
                label: qsTr("Shift")
                onTapped: {
                    const now = Date.now()
                    if (kb.shift === 1 && now - kb.lastShift < 350) kb.shift = 2
                    else kb.shift = kb.shift === 0 ? 1 : 0
                    kb.lastShift = now
                }
            }
            Repeater {
                model: "zxcvbnm".split("")
                TermKey {
                    required property string modelData
                    width: fourth.cell
                    height: kb.keyHeight
                    label: kb.shown(modelData)
                    alternatives: kb.held[modelData] || []
                    onTapped: kb.type(modelData)
                    onChose: (t) => { kb.typed(t); if (kb.shift === 1) kb.shift = 0 }
                }
            }
            TermKey {
                width: fourth.cell * 1.5
                height: kb.keyHeight
                fill: TermColours.fn
                iconPath: "M21 5H9l-6 7 6 7h12zM16 9.5l-5 5M11 9.5l5 5"
                label: qsTr("Delete")
                repeats: true
                onTapped: kb.pressed("Backspace")
            }
        }

        Row {
            id: fifth
            width: column.width
            spacing: kb.gap
            // . 1, space 5, _ 1, Enter 2, as the board's flex weights.
            readonly property real unit: (width - 3 * kb.gap) / 9
            TermKey {
                width: fifth.unit
                height: kb.keyHeight
                fill: TermColours.fn
                label: kb.shown(".")
                family: Prefs.mono
                alternatives: kb.held["."]
                onTapped: kb.type(".")
                onChose: (t) => kb.typed(t)
            }
            TermKey {
                width: fifth.unit * 5
                height: kb.keyHeight
                label: qsTr("space")
                fontSize: 14
                ink: TermColours.soft(0.6)
                onTapped: kb.typed(" ")
            }
            TermKey {
                width: fifth.unit
                height: kb.keyHeight
                fill: TermColours.fn
                label: kb.shown("_")
                family: Prefs.mono
                alternatives: kb.held["_"]
                onTapped: kb.type("_")
                onChose: (t) => kb.typed(t)
            }
            TermKey {
                width: fifth.unit * 2
                height: kb.keyHeight
                fill: Theme.accent
                ink: "#13161b"
                iconPath: "M20 5v7a3 3 0 0 1-3 3H5M9 11l-4 4 4 4"
                label: qsTr("Enter")
                onTapped: kb.pressed("Enter")
            }
        }
    }
}
