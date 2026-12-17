pragma Singleton
import QtQuick
import WildSettings.Backend

// Mode schedules: day names, and the systemd user timer that runs
// /usr/libexec/wild-settings/wild-modes at every start and end time.
QtObject {
    readonly property var allDays: ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
    readonly property var dayNames: ({ mon: qsTr("Mon"), tue: qsTr("Tue"), wed: qsTr("Wed"), thu: qsTr("Thu"),
                                       fri: qsTr("Fri"), sat: qsTr("Sat"), sun: qsTr("Sun") })
    readonly property var fullNames: ({ mon: qsTr("Monday"), tue: qsTr("Tuesday"), wed: qsTr("Wednesday"), thu: qsTr("Thursday"),
                                        fri: qsTr("Friday"), sat: qsTr("Saturday"), sun: qsTr("Sunday") })

    function daysText(days) {
        const d = allDays.filter(x => days.indexOf(x) >= 0)
        if (d.length === 7) return qsTr("every day")
        if (d.length === 0) return qsTr("no days")
        if (d.join() === "mon,tue,wed,thu,fri") return qsTr("weekdays")
        if (d.join() === "sat,sun") return qsTr("weekends")
        return d.map(x => dayNames[x]).join(", ")
    }

    // Rewrites the timer from modes.conf (an IniFile) and starts or stops it.
    function apply(modes) {
        const times = []
        for (const [prefix, sw, start] of [["dnd", "schedule", "22:00"], ["bedtime", "enabled", "23:00"]]) {
            if (!modes.boolValue(prefix + "/" + sw, false)) continue
            times.push(String(modes.value(prefix + "/start", start)), String(modes.value(prefix + "/end", "07:00")))
        }
        const dir = Sys.configDir() + "/systemd/user"
        if (times.length === 0) {
            Sys.start("systemctl", ["--user", "disable", "--now", "wild-modes.timer"], () => {
                Sys.removeFile(dir + "/wild-modes.timer")
                Sys.removeFile(dir + "/wild-modes.service")
                Sys.start("systemctl", ["--user", "daemon-reload"], () => {})
            })
            Sys.start("/usr/libexec/wild-settings/wild-modes", [], () => {})
            return
        }
        const unique = times.filter((t, i) => times.indexOf(t) === i)
        Sys.writeFile(dir + "/wild-modes.service",
            "# Written by Wild OS Settings > Modes.\n[Unit]\nDescription=Wild OS mode schedules\n\n" +
            "[Service]\nType=oneshot\nExecStart=/usr/libexec/wild-settings/wild-modes\n")
        Sys.writeFile(dir + "/wild-modes.timer",
            "# Written by Wild OS Settings > Modes.\n[Unit]\nDescription=Wild OS mode schedules\n\n[Timer]\n" +
            unique.map(t => "OnCalendar=*-*-* " + t + ":00\n").join("") +
            "OnStartupSec=20\nPersistent=true\nAccuracySec=1s\n\n[Install]\nWantedBy=timers.target\n")
        Sys.start("systemctl", ["--user", "daemon-reload"], () =>
            Sys.start("systemctl", ["--user", "enable", "--now", "wild-modes.timer"], () =>
                Sys.start("systemctl", ["--user", "restart", "wild-modes.timer"], () =>
                    Sys.start("/usr/libexec/wild-settings/wild-modes", [], () => {}))))
    }
}
