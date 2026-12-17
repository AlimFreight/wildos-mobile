import QtQuick
import Wild.Ui
import WildSettings.Backend

// Apps, as Android lays it out: recently opened apps, every app, and the
// default apps. "Recently opened" comes from the journal: the shell starts
// every app in its own systemd scope (app-wild-ID-PID.scope), and systemd
// logs each start.
Page {
    id: page
    title: qsTr("Apps")

    property var recent: []
    property bool loaded: false

    function ago(ms) {
        const m = Math.round((Date.now() - ms) / 60000)
        if (m < 1) return qsTr("Opened just now")
        if (m < 60) return m === 1 ? qsTr("Opened 1 minute ago") : qsTr("Opened %1 minutes ago").arg(m)
        const h = Math.round(m / 60)
        if (h < 24) return h === 1 ? qsTr("Opened 1 hour ago") : qsTr("Opened %1 hours ago").arg(h)
        const d = Math.round(h / 24)
        return d === 1 ? qsTr("Opened yesterday") : qsTr("Opened %1 days ago").arg(d)
    }

    function load() {
        Sys.start("journalctl", ["--user", "--no-pager", "-o", "short-unix", "--since", "-30d", "-g", "Started app-wild-"], r => {
            const seen = {}
            const list = []
            const lines = r.out.split("\n").reverse()
            for (const line of lines) {
                const m = line.match(/^(\d+)\.\d+ .*Started app-wild-(.+)-\d+\.scope/)
                if (!m) continue
                const id = m[2].replace(/\\x([0-9a-f]{2})/g, (s, h) => String.fromCharCode(parseInt(h, 16)))
                if (seen[id] || id === "org.wildos.Settings") continue
                seen[id] = true
                const app = Apps.describe(id)
                if (!app.id) continue
                list.push({ id: app.id, name: app.name, icon: app.icon, when: parseInt(m[1]) * 1000 })
                if (list.length === 3) break
            }
            page.recent = list
            page.loaded = true
        })
    }
    Component.onCompleted: load()

    Heading { text: qsTr("Recently opened apps") }

    Group {
        Repeater {
            model: page.recent
            delegate: ListRow {
                required property var modelData
                iconSource: modelData.icon
                title: modelData.name
                subtitle: page.ago(modelData.when)
                minHeight: 64
                onClicked: page.pageStack.push(Qt.resolvedUrl("AppInfoPage.qml"), { appId: modelData.id })
            }
        }
        GlyphRow {
            visible: page.loaded && page.recent.length === 0
            glyph: "history"
            title: qsTr("No apps opened lately")
            chevron: false
            interactive: false
        }
        GlyphRow {
            objectName: "apps-all"
            glyph: "grid"
            title: qsTr("See all %1 apps").arg(Apps.count)
            onClicked: page.pageStack.push(Qt.resolvedUrl("AppsPage.qml"))
        }
    }

    Heading { text: qsTr("General") }

    Group {
        GlyphRow {
            objectName: "apps-defaults"
            glyph: "star"
            title: qsTr("Default apps")
            subtitle: qsTr("Browser, phone, messages and camera")
            onClicked: page.pageStack.push(Qt.resolvedUrl("DefaultAppsPage.qml"))
        }
        GlyphRow {
            glyph: "eye"
            title: qsTr("Permissions")
            subtitle: qsTr("Camera, microphone and location for each app")
            onClicked: page.pageStack.push(Qt.resolvedUrl("PrivacyPage.qml"))
        }
    }
}
