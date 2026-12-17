import QtQuick
import Wild.Ui
import WildSettings.Backend

// Modes: Do not disturb now and on a schedule, Bedtime, and who can still
// reach you. Do not disturb is shell.conf doNotDisturb, the switch the
// pull-down's Quiet tile uses. Schedules live in modes.conf and are run by
// a systemd user timer (wild-modes.timer) that Settings writes, so they
// work with Settings closed.
Page {
    id: page
    title: qsTr("Modes")

    IniFile { id: shell; name: "shell" }
    IniFile { id: modes; name: "modes" }

    readonly property bool dnd: shell.revision >= 0 && shell.boolValue("doNotDisturb", false)
    readonly property bool exceptionsHonoured: Sys.shellCan("dndExceptions")
    readonly property string calls: modes.revision >= 0 ? String(modes.value("exceptions/calls", "everyone")) : "everyone"
    readonly property bool repeatCallers: modes.revision >= 0 && modes.boolValue("exceptions/repeatCallers", true)

    function scheduleText(prefix, sw) {
        if (modes.revision < 0 || !modes.boolValue(prefix + "/" + sw, false)) return qsTr("Off")
        return qsTr("%1 to %2, %3").arg(modes.value(prefix + "/start", prefix === "bedtime" ? "23:00" : "22:00"))
                                   .arg(modes.value(prefix + "/end", "07:00"))
                                   .arg(Schedule.daysText(modes.listValue(prefix + "/days", Schedule.allDays)))
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "dnd-switch"
            icon: "moon"
            title: qsTr("Do not disturb")
            subtitle: qsTr("Notifications arrive quietly, without a banner or sound")
            checked: page.dnd
            onToggled: (on) => shell.setValue("doNotDisturb", on)
        }
        GlyphRow {
            objectName: "dnd-schedule"
            glyph: "calendar"
            title: qsTr("Schedule")
            subtitle: page.scheduleText("dnd", "schedule")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ModeSchedulePage.qml"), { mode: "dnd" })
        }
    }

    Heading { text: qsTr("Sleep") }

    Group {
        GlyphRow {
            objectName: "bedtime-row"
            glyph: "bed"
            title: qsTr("Bedtime")
            subtitle: page.scheduleText("bedtime", "enabled")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ModeSchedulePage.qml"), { mode: "bedtime" })
        }
    }

    Heading { text: qsTr("Who can still reach you") }

    Group {
        GlyphRow {
            glyph: "phone"
            title: qsTr("Calls")
            subtitle: !page.exceptionsHonoured ? qsTr("Everyone. Calls always ring in Do not disturb.")
                    : page.calls === "starred" ? qsTr("Starred contacts only")
                    : page.calls === "none" ? qsTr("Nobody") : qsTr("Everyone")
            interactive: page.exceptionsHonoured
            chevron: page.exceptionsHonoured
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("Calls"), current: page.calls,
                    options: [
                        { value: "everyone", label: qsTr("Everyone") },
                        { value: "starred", label: qsTr("Starred contacts"), detail: qsTr("People you starred in Contacts") },
                        { value: "none", label: qsTr("Nobody") }
                    ]
                })
                p.picked.connect((v) => modes.setValue("exceptions/calls", v))
            }
        }
        SwitchRow {
            glyph: "repeat"
            title: qsTr("Repeat callers")
            subtitle: qsTr("A second call from the same number within 15 minutes rings")
            visible: page.exceptionsHonoured && page.calls !== "everyone"
            checked: page.repeatCallers
            onToggled: (on) => modes.setValue("exceptions/repeatCallers", on)
        }
        GlyphRow {
            glyph: "message"
            title: qsTr("Priority conversations")
            subtitle: qsTr("Chosen in Notifications")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ConversationsPage.qml"))
        }
        GlyphRow {
            glyph: "clock"
            title: qsTr("Alarms")
            subtitle: qsTr("Always sound")
            chevron: false
            interactive: false
        }
    }

    Note {
        visible: !page.exceptionsHonoured
        text: qsTr("Do not disturb in this version quiets notifications only; calls and alarms still ring.")
    }
}
