import QtQuick
import Wild.Ui
import WildSettings.Backend

// Date and time through systemd-timedated (timedatectl): automatic time
// from the network (systemd-timesyncd), the time zone, and the 24-hour
// clock (GNOME's clock-format key, which the shell's clock reads).
Page {
    id: page
    title: qsTr("Date and time")

    property bool ntp: false
    property bool canNtp: true
    property string zone: ""
    property string error: ""
    property bool h24: Sys.gsetting("org.gnome.desktop.interface", "clock-format") !== "12h"
    property var now: new Date()

    Timer { interval: 1000; running: page.visible; repeat: true; onTriggered: page.now = new Date() }

    function read() {
        Sys.start("timedatectl", ["show"], r => {
            page.zone = (r.out.match(/Timezone=(.*)/) || [])[1] || ""
            page.ntp = /\nNTP=yes/.test("\n" + r.out)
            page.canNtp = !/CanNTP=no/.test(r.out)
        })
    }
    Component.onCompleted: read()
    onVisibleChanged: if (visible) read()

    function run(args) {
        Sys.start("timedatectl", args, r => {
            page.error = r.code === 0 ? "" : r.err.trim()
            read()
        })
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "datetime-auto"
            glyph: "clock"
            title: qsTr("Set time automatically")
            subtitle: page.canNtp ? qsTr("From time servers on the internet") : qsTr("Not available on this phone")
            enabled: page.canNtp
            checked: page.ntp
            onToggled: (on) => page.run(["set-ntp", on ? "true" : "false"])
        }
        GlyphRow {
            objectName: "datetime-zone"
            glyph: "browser"
            title: qsTr("Time zone")
            subtitle: page.zone.replace(/_/g, " ")
            onClicked: page.pageStack.push(Qt.resolvedUrl("TimeZonePage.qml"), { current: page.zone })
                           .picked.connect(() => page.read())
        }
        GlyphRow {
            glyph: "calendar"
            title: qsTr("Date and time now")
            subtitle: page.now.toLocaleString(Qt.locale(), page.h24 ? "dddd d MMMM yyyy, HH:mm" : "dddd d MMMM yyyy, h:mm ap")
            chevron: false
            interactive: false
        }
    }

    Heading { text: qsTr("Format") }

    Group {
        SwitchRow {
            objectName: "datetime-24h"
            glyph: "clock"
            title: qsTr("Use 24-hour format")
            subtitle: page.h24 ? "13:00" : "1:00 pm"
            checked: page.h24
            onToggled: (on) => {
                Sys.setGsetting("org.gnome.desktop.interface", "clock-format", on ? "'24h'" : "'12h'")
                // The shell's clocks read style.conf.
                TreeStore.styleConf.setValue("clock/24h", on)
                page.h24 = on
            }
        }
    }

    Note {
        visible: page.error.length > 0
        text: page.error
        color: Theme.privacyOn
    }
}
