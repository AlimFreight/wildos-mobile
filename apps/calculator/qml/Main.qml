import QtQuick
import QtQuick.Window
import Wild.Ui
import "engine.js" as Engine

// Calculator: the sum you are typing, the answer as you type, and the last
// sum kept above it. Keys are 76 point circles on the 390 point canvas.
Window {
    id: win
    width: 390
    height: 844
    visible: true
    color: Theme.bgApp
    title: qsTr("Calculator")

    Binding { target: Theme; property: "screenWidth"; value: win.width }
    FollowStyle {}

    property string entry: ""
    property string lastSum: ""

    readonly property real live: Engine.evaluate(entry)
    readonly property string shown: entry.length === 0 ? "0" : entry

    function press(k) {
        if (k === "AC") { entry = ""; lastSum = ""; return }
        if (k === "⌫") { entry = entry.slice(0, -1); return }
        if (k === "=") {
            if (!isNaN(live) && entry.length > 0) {
                lastSum = entry + " = " + Engine.format(live)
                entry = Engine.format(live).replace(/[^0-9.\-]/g, "").replace("-", "−")
            }
            return
        }
        const ops = "+−×÷"
        const last = entry.slice(-1)
        if (ops.indexOf(k) >= 0 && ops.indexOf(last) >= 0) {
            entry = entry.slice(0, -1) + k
            return
        }
        if (k === "." ) {
            const tail = entry.split(/[+−×÷]/).pop()
            if (tail.indexOf(".") >= 0) return
            if (tail.length === 0) k = "0."
        }
        entry += k
    }

    // Typing on a keyboard works as well.
    Item {
        focus: true
        anchors.fill: parent
        Keys.onPressed: (e) => {
            const map = {"*": "×", "/": "÷", "-": "−", "+": "+", ".": ".", ",": ".", "%": "%"}
            if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.text === "=") win.press("=")
            else if (e.key === Qt.Key_Backspace) win.press("⌫")
            else if (e.key === Qt.Key_Escape) win.press("AC")
            else if (e.text >= "0" && e.text <= "9") win.press(e.text)
            else if (map[e.text] !== undefined) win.press(map[e.text])
        }
    }

    Column {
        id: display
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: keys.top
        anchors.margins: Theme.u(22)
        anchors.bottomMargin: Theme.u(28)
        spacing: Theme.u(6)

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignRight
            text: win.lastSum
            visible: text.length > 0
            size: 17
            color: Theme.textSecondary
            elide: Text.ElideLeft
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignRight
            text: win.shown
            size: win.shown.length > 9 ? 44 : 64
            weight: 300
            tracking: -0.02
            elide: Text.ElideLeft
            Accessible.role: Accessible.StaticText
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignRight
            readonly property bool useful: win.entry.length > 0 && !isNaN(win.live) && /[+−×÷%]/.test(win.entry)
            text: useful ? "= " + Engine.format(win.live) : ""
            size: 22
            color: Theme.textSecondary
            height: Theme.fs(30)
        }
    }

    Grid {
        id: keys
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(28)
        columns: 4
        rowSpacing: Theme.u(14)
        columnSpacing: Theme.u(14)
        readonly property real k: Theme.u(76)

        Repeater {
            model: [
                ["AC", "fn"], ["⌫", "fn"], ["%", "fn"], ["÷", "op"],
                ["7", "digit"], ["8", "digit"], ["9", "digit"], ["×", "op"],
                ["4", "digit"], ["5", "digit"], ["6", "digit"], ["−", "op"],
                ["1", "digit"], ["2", "digit"], ["3", "digit"], ["+", "op"],
                ["0", "digit"], [".", "digit"], ["00", "digit"], ["=", "equals"]
            ]
            delegate: Key {
                required property var modelData
                width: keys.k
                height: keys.k
                label: modelData[0]
                kind: modelData[1]
                onPressed: win.press(modelData[0])
            }
        }
    }
}
