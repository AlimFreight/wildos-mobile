import QtQuick
import Wild.Ui

// The two rows above the keyboard, as on the Session board. Ctrl and Alt
// stay lit until the next key uses them.
Rectangle {
    id: extra
    property bool ctrl: false
    property bool alt: false
    signal typed(string text)
    signal pressed(string key)
    signal toggled(string modifier)

    color: TermColours.panel
    implicitHeight: grid.height + Theme.u(2 + 8)

    readonly property var keys: [
        ["Esc", "key", "Esc"], ["/", "char", "/"], ["-", "char", "-"], ["~", "char", "~"],
        ["Home", "key", "Home"], ["↑", "key", "Up"], ["End", "key", "End"], ["PgUp", "key", "PgUp"],
        ["Tab", "key", "Tab"], ["Ctrl", "mod", "ctrl"], ["Alt", "mod", "alt"], ["|", "char", "|"],
        ["←", "key", "Left"], ["↓", "key", "Down"], ["→", "key", "Right"], ["PgDn", "key", "PgDn"]
    ]

    Grid {
        id: grid
        x: Theme.u(8)
        y: Theme.u(2)
        width: parent.width - Theme.u(16)
        columns: 8
        spacing: Theme.u(5)
        readonly property real cell: (width - 7 * spacing) / 8

        Repeater {
            model: extra.keys
            TermKey {
                required property var modelData
                readonly property bool on: modelData[1] === "mod" && extra[modelData[2]]
                readonly property bool symbol: modelData[1] === "char"
                width: grid.cell
                height: Theme.u(34)
                label: modelData[0]
                Accessible.name: modelData[1] === "key" ? modelData[2] : modelData[0]
                fontSize: symbol ? 15 : 13
                family: symbol ? Prefs.mono : Theme.fontUi
                weight: 600
                fill: on ? Theme.accent : TermColours.chip
                ink: on ? "#13161b" : TermColours.chipInk
                Behavior on fill { ColorAnimation { duration: Theme.ms(150) } }
                repeats: ["Up", "Down", "Left", "Right", "PgUp", "PgDn"].indexOf(modelData[2]) >= 0
                onTapped: {
                    if (modelData[1] === "mod") extra.toggled(modelData[2])
                    else if (modelData[1] === "char") extra.typed(modelData[2])
                    else extra.pressed(modelData[2])
                }
            }
        }
    }
}
