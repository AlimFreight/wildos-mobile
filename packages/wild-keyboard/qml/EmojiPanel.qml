import QtQuick
import Wild.Ui
import WildKeyboard
import WildKeyboard.Backend

// Emoji, from the smiley key, in place of the keys: the ones used lately
// first (this session only), then the common sets. ABC goes back to the
// letters.
Rectangle {
    id: panel
    property real s: 1
    property var recent: []
    signal picked(string emoji)
    signal back()
    signal erase()

    color: KeyColours.panel

    readonly property var sets: [
        "😀😃😄😁😆😅😂🤣🙂🙃😉😊😇🥰😍🤩😘😗😚😙😋😛😜🤪😝🤗🤭🤫🤔🤐🤨😐😑😶😏😒🙄😬😌😔😪😴😷🤒🤕🥵🥶🥴😵🤯🤠🥳😎🤓🧐😕😟🙁😮😯😲😳🥺😦😧😨😰😥😢😭😱😖😣😞😓😩😫🥱😤😡😠🤬",
        "👍👎👌✌🤞🤟🤘🤙👈👉👆👇☝👋🤚🖐✋🖖👏🙌👐🤲🤝🙏💪",
        "❤🧡💛💚💙💜🖤🤍🤎💔❣💕💞💓💗💖💘💝✨⭐🌟🔥💯🎉🎊🎂🎁",
        "☕🍵🍺🍷🍕🍔🍟🌮🍣🍜🍰🍫🍎🍌🍓🥑🌸🌹🌻🌈☀🌙⛅🌧❄⚡🐶🐱🐭🐰🦊🐻🐼🐨🐯🦁🐮🐷🐸🐵🐔🐧🐦",
        "⚽🏀🏈🎾🏐🎮🎧🎵🎶📷📱💻⌚💡📌📎✏📚🚗🚕🚌🚲✈🚀🏠🏖⏰📅✅❌❓❗"
    ]
    // Whole emoji: most are two UTF-16 code units (a surrogate pair), which
    // this engine's Array.from would split.
    function split(text) {
        const out = []
        for (let i = 0; i < text.length; ++i) {
            const c = text.charCodeAt(i)
            if (c >= 0xd800 && c <= 0xdbff && i + 1 < text.length) {
                out.push(text.slice(i, i + 2))
                ++i
            } else {
                out.push(text[i])
            }
        }
        return out
    }
    readonly property var all: {
        let list = []
        for (const e of recent) {
            if (list.indexOf(e) < 0)
                list.push(e)
        }
        for (const set of sets) {
            for (const e of split(set)) {
                if (list.indexOf(e) < 0)
                    list.push(e)
            }
        }
        return list
    }

    GridView {
        id: grid
        x: Math.round(4 * panel.s)
        width: parent.width - 2 * x
        height: parent.height - Math.round((44 + 6 + 10 + 19 + 10) * panel.s)
        clip: true
        cellWidth: width / 8
        cellHeight: Math.round(44 * panel.s)
        boundsBehavior: Flickable.StopAtBounds
        model: panel.all
        delegate: Item {
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                anchors.fill: parent
                anchors.margins: 2 * panel.s
                radius: 8 * panel.s
                color: KeyColours.letter
                visible: area.pressed
            }
            EmojiGlyph {
                anchors.fill: parent
                text: modelData
                pixelSize: Math.round(26 * panel.s)
            }
            MouseArea {
                id: area
                anchors.fill: parent
                onClicked: {
                    System.tick()
                    panel.picked(modelData)
                }
            }
        }
    }

    // ABC, space and backspace along the bottom, as on the letter pages.
    Row {
        x: Math.round(4 * panel.s)
        y: grid.height + Math.round(10 * panel.s)
        spacing: Math.round(5 * panel.s)
        Repeater {
            model: [["ABC", 56], ["space", 226], ["erase", 90]]
            Rectangle {
                width: Math.round(modelData[1] * panel.s)
                height: Math.round(44 * panel.s)
                radius: 8 * panel.s
                color: keyArea.pressed ? KeyColours.letterPressed : (modelData[0] === "space" ? KeyColours.letter : KeyColours.fn)
                Text {
                    visible: modelData[0] !== "erase"
                    anchors.centerIn: parent
                    text: modelData[0]
                    color: modelData[0] === "space" ? Theme.textSecondary : Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Math.round((modelData[0] === "space" ? 15 : 16) * panel.s)
                }
                Icon {
                    visible: modelData[0] === "erase"
                    anchors.centerIn: parent
                    path: "M21 5H9l-6 7 6 7h12a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1z M17 9l-5 6M12 9l5 6"
                    size: 22
                }
                MouseArea {
                    id: keyArea
                    anchors.fill: parent
                    onPressed: System.tick()
                    onClicked: {
                        if (modelData[0] === "ABC")
                            panel.back()
                        else if (modelData[0] === "space")
                            panel.picked(" ")
                        else
                            panel.erase()
                    }
                }
            }
        }
    }
}
