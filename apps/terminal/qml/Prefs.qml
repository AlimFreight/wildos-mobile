pragma Singleton
import QtQuick
import QtCore

// What Terminal settings change, kept between starts.
Settings {
    property real fontSize: 13
    property string theme: "wild"
    property string cursorShape: "block"
    property bool cursorBlink: true
    property string extraKeys: "two"
    property bool volumeCtrl: true
    property bool vibrate: false
    property bool background: true
    property bool keepScreenOn: false
    property string bell: "vibrate"
    property string shell: ""
    property string startIn: "~"
    property bool suggestions: true
    property bool agentForwarding: false
    property bool runInAll: false

    readonly property string mono: "JetBrains Mono NL"
    readonly property var themes: [["wild", qsTr("Wild, like the phone")], ["wilddark", qsTr("Wild dark")], ["wildlight", qsTr("Wild light")], ["classic", qsTr("Classic")]]
    readonly property var bells: [["vibrate", qsTr("Vibrate")], ["flash", qsTr("Flash the screen")], ["off", qsTr("Off")]]
    function label(list, value) {
        for (const o of list) if (o[0] === value) return o[1]
        return list[0][1]
    }
}
