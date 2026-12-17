import QtQuick
import Wild.Ui
import WildSettings.Backend

// Battery (UPower). A phone without a readable battery, such as the
// emulator, says so rather than showing a made-up level.
Page {
    id: page
    title: qsTr("Battery")

    Gap { size: 16 }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: col.height + 2 * Theme.u(20)
        radius: Theme.u(Theme.radiusBanner)
        color: Theme.card

        Column {
            id: col
            x: Theme.u(20)
            y: Theme.u(20)
            width: parent.width - 2 * x
            spacing: Theme.u(12)
            Row {
                spacing: Theme.u(10)
                Label {
                    text: Device.hasBattery ? Device.batteryPercent + "%" : qsTr("No battery")
                    size: Device.hasBattery ? 40 : 26
                    weight: 600
                    tracking: -0.02
                }
                Label {
                    visible: Device.hasBattery && Device.charging
                    anchors.baseline: parent.children[0].baseline
                    text: qsTr("Charging")
                    size: 15
                    weight: 600
                    color: "#7fd99a"
                }
            }
            Rectangle {
                visible: Device.hasBattery
                width: parent.width
                height: Theme.u(12)
                radius: height / 2
                color: Theme.switchOff
                AccentFill {
                    height: parent.height
                    width: Math.max(height, parent.width * Device.batteryPercent / 100)
                }
            }
            Label {
                width: parent.width
                text: Device.batteryDetail
                size: 15
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
        }
    }

    Gap { size: 20 }

    ListGroup {
        visible: Device.hasPowerSaver
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "battery"
            title: qsTr("Battery saver")
            subtitle: qsTr("Slows the phone a little so the battery lasts longer")
            minHeight: 66
            chevron: false
            onClicked: Device.setPowerSaver(!Device.powerSaver)
            Switch { checked: Device.powerSaver; onToggled: (c) => Device.setPowerSaver(c) }
        }
    }

    // What each running app has cost in processor time since it started,
    // from its systemd scope's cgroup (the shell starts every app in
    // app-wild-ID-PID.scope). Linux cannot measure battery per app, so the
    // page shows the measure that drives it and says so.
    property var usage: []
    function readUsage() {
        Sys.start("sh", ["-c", "for d in /sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/app.slice/app-wild-*.scope; do [ -f \"$d/cpu.stat\" ] && echo \"${d##*/} $(sed -n 's/^usage_usec //p' \"$d/cpu.stat\")\"; done"], r => {
            const total = {}
            for (const line of r.out.split("\n")) {
                const m = line.match(/^app-wild-(.+)-\d+\.scope (\d+)$/)
                if (!m) continue
                const id = m[1].replace(/\x([0-9a-f]{2})/g, (s, h) => String.fromCharCode(parseInt(h, 16)))
                total[id] = (total[id] || 0) + parseInt(m[2])
            }
            const list = Object.keys(total).map(id => ({ id: id, usec: total[id] })).filter(a => Apps.exists(a.id))
            list.sort((a, b) => b.usec - a.usec)
            page.usage = list.slice(0, 8)
        })
    }
    function cpuText(usec) {
        const s = Math.round(usec / 1e6)
        if (s < 60) return qsTr("%1 s of processor time").arg(s)
        const m = Math.round(s / 60)
        return m < 60 ? qsTr("%1 min of processor time").arg(m) : qsTr("%1 h %2 min of processor time").arg(Math.floor(m / 60)).arg(m % 60)
    }
    Component.onCompleted: { readUsage(); readBackground() }
    refreshable: true
    onRefresh: { readUsage(); readBackground(); refreshing = false }

    Heading { text: qsTr("Apps using the most now") }

    Group {
        visible: page.usage.length > 0
        Repeater {
            model: page.usage
            delegate: ListRow {
                required property var modelData
                iconSource: Apps.icon(modelData.id)
                title: Apps.name(modelData.id)
                subtitle: page.cpuText(modelData.usec)
                minHeight: 64
                onClicked: page.pageStack.push(Qt.resolvedUrl("AppInfoPage.qml"), { appId: modelData.id })
            }
        }
    }

    Note {
        text: page.usage.length === 0 ? qsTr("No apps are open.")
            : qsTr("Processor time since each app opened, which is most of what an app costs in battery. Closing an app resets it.")
    }

    // Store apps allowed to run in the background (wild-apps, D102): what
    // each is doing, what it has used, and a switch to stop it.
    property var background: []
    function readBackground() {
        Sys.start("wild-apps", ["background", "--list"], r => {
            try { page.background = JSON.parse(r.out) } catch (e) { page.background = [] }
        })
    }
    function backgroundText(b) {
        if (!b.allowed) return qsTr("Not allowed")
        if (!b.running) return b.reason || qsTr("Allowed, not running now")
        return qsTr("Running, %1 s of processor, %2").arg(Math.round(b.cpuSeconds)).arg(Sys.size(b.memory))
               + (b.restarts > 0 ? ", " + qsTr("restarted %1 times").arg(b.restarts) : "")
    }

    Heading {
        objectName: "battery-background"
        text: qsTr("Running in the background")
    }

    Group {
        visible: page.background.length > 0
        Repeater {
            model: page.background
            delegate: ListRow {
                id: bgRow
                required property var modelData
                iconSource: Apps.exists(modelData.id) ? Apps.icon(modelData.id) : ""
                iconStyle: iconSource.toString().length > 0 ? "image" : "circle"
                icon: "apps"
                title: modelData.name
                subtitle: page.backgroundText(modelData)
                minHeight: 66
                chevron: false
                onClicked: page.pageStack.push(Qt.resolvedUrl("AppInfoPage.qml"), { appId: modelData.id })
                Switch {
                    checked: bgRow.modelData.allowed
                    onToggled: (on) => Sys.start("wild-apps", ["background", bgRow.modelData.id, on ? "on" : "off"], () => page.readBackground())
                }
            }
        }
    }

    Note {
        visible: page.background.length === 0
        gap: 4
        text: Sys.has("wild-apps") ? qsTr("No app asks to run in the background.") : qsTr("Store apps are not installed on this phone.")
    }
}
