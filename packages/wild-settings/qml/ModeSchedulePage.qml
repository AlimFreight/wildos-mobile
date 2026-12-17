import QtQuick
import Wild.Ui
import WildSettings.Backend

// A schedule for Do not disturb (mode "dnd") or Bedtime ("bedtime"):
// on or off, start, end and days. Both turn on Do not disturb for their
// hours; Settings writes the timer that does it.
Page {
    id: page
    property string mode: "dnd"
    title: mode === "bedtime" ? qsTr("Bedtime") : qsTr("Schedule")

    IniFile { id: modes; name: "modes" }

    readonly property string sw: mode === "bedtime" ? "enabled" : "schedule"
    readonly property bool on: modes.revision >= 0 && modes.boolValue(mode + "/" + sw, false)
    readonly property string start: modes.revision >= 0 ? String(modes.value(mode + "/start", mode === "bedtime" ? "23:00" : "22:00")) : ""
    readonly property string end: modes.revision >= 0 ? String(modes.value(mode + "/end", "07:00")) : ""
    readonly property var days: modes.revision >= 0 ? modes.listValue(mode + "/days", Schedule.allDays) : []

    function set(key, value) {
        modes.setValue(mode + "/" + key, value)
        Schedule.apply(modes)
    }

    readonly property var times: {
        const out = []
        for (let m = 0; m < 24 * 60; m += 30) {
            const v = String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0")
            out.push({ value: v, label: v })
        }
        return out
    }
    function pickTime(key, title, current) {
        const p = pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), { title: title, options: times, current: current })
        p.picked.connect((v) => page.set(key, v))
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "schedule-switch"
            glyph: page.mode === "bedtime" ? "bed" : "calendar"
            title: page.mode === "bedtime" ? qsTr("Use Bedtime") : qsTr("Turn on automatically")
            subtitle: page.mode === "bedtime" ? qsTr("Do not disturb for the night, so the phone stays quiet while you sleep")
                                              : qsTr("Do not disturb at the same times each week")
            checked: page.on
            onToggled: (v) => page.set(page.sw, v)
        }
    }

    Heading { text: qsTr("When") }

    Group {
        GlyphRow {
            glyph: "clock"
            title: qsTr("Starts")
            value: page.start
            onClicked: page.pickTime("start", qsTr("Starts"), page.start)
        }
        GlyphRow {
            glyph: "clock"
            title: qsTr("Ends")
            value: page.end + (page.end <= page.start ? qsTr(" next day") : "")
            onClicked: page.pickTime("end", qsTr("Ends"), page.end)
        }
    }

    Heading { text: qsTr("Days") }

    Group {
        Repeater {
            model: Schedule.allDays
            delegate: CheckRow {
                required property string modelData
                title: Schedule.fullNames[modelData]
                minHeight: 52
                selected: page.days.indexOf(modelData) >= 0
                onClicked: {
                    const d = page.days.filter(x => x !== modelData)
                    if (!selected) d.push(modelData)
                    page.set("days", Schedule.allDays.filter(x => d.indexOf(x) >= 0))
                }
            }
        }
    }

    Note { text: qsTr("Do not disturb you turn on yourself stays on until you turn it off. A schedule only ends what it started.") }
}
