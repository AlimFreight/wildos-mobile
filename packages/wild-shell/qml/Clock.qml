pragma Singleton
import QtQuick
import WildShell.Backend

// 24-hour time and day-first dates ("Friday 20 November"), updated on the
// minute. It ticks with the screen off too: the panel comes back on showing
// the frame drawn before it went off, so a clock that caught up only on wake
// showed the old minute first, and screenshots taken by the waking press
// kept it. One update a minute is nothing next to that; a resume from
// suspend still refreshes it at once.
QtObject {
    id: clock
    property date now: new Date()
    // Settings > System > Date and time > Use 24-hour format.
    // 12-hour as Android's status bar has it, "1:05" with no am or pm (Qt's
    // h is 24-hour unless the format has AP).
    readonly property string time: Style.clock24 ? Qt.formatTime(now, "HH:mm")
        : ((now.getHours() % 12) || 12) + Qt.formatTime(now, ":mm")
    readonly property string date: Qt.formatDate(now, "dddd d MMMM")
    readonly property string greeting: {
        const h = now.getHours()
        if (h < 5) return "Good night."
        if (h < 12) return "Good morning."
        if (h < 18) return "Good afternoon."
        return "Good evening."
    }

    property Timer timer: Timer {
        interval: 1000 * (60 - new Date().getSeconds())
        running: true
        repeat: true
        onTriggered: clock.refresh()
    }
    function refresh() {
        now = new Date()
        timer.interval = 1000 * (60 - now.getSeconds())
        if (timer.running) timer.restart()
    }
    property Connections power: Connections {
        target: Power
        function onScreenOnChanged() { if (Power.screenOn) clock.refresh() }
        function onResumed() { clock.refresh() }
    }
}
