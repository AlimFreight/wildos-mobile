import QtQuick
import Wild.Ui
import WildSettings.Backend

// Notification history: the last 24 hours of notifications, newest first.
// The shell appends one JSON line per notification to
// ~/.local/share/wildos/notifications/history.jsonl while history is on
// and trims it to a day; nothing leaves the phone.
Page {
    id: page
    title: qsTr("Notification history")

    IniFile { id: conf; name: "notifications" }
    readonly property bool on: conf.revision >= 0 && conf.boolValue("history", false)
    readonly property string file: Sys.dataDir() + "/wildos/notifications/history.jsonl"
    property var items: []

    function load() {
        const day = Date.now() - 24 * 3600 * 1000
        const out = []
        for (const line of Sys.readFile(file).split("\n")) {
            if (line.trim().length === 0) continue
            try {
                const n = JSON.parse(line)
                const t = Date.parse(n.time)
                if (t >= day) out.push({ app: n.app || "", name: n.appName || n.app || "", summary: n.summary || "", body: n.body || "", t: t })
            } catch (e) {}
        }
        items = out.reverse()
    }
    function when(t) {
        return new Date(t).toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }

    refreshable: true
    onRefresh: { load(); refreshing = false }
    Component.onCompleted: load()

    property bool confirmClear: false

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "history-switch"
            glyph: "history"
            title: qsTr("Use notification history")
            subtitle: qsTr("Keeps what notifications said for a day, on this phone")
            checked: page.on
            onToggled: (v) => {
                conf.setValue("history", v)
                if (!v) Sys.writeFile(page.file, "", true)
                page.load()
            }
        }
    }

    Heading {
        visible: page.on
        text: qsTr("Last 24 hours")
    }

    Group {
        visible: page.on && page.items.length > 0
        Repeater {
            model: page.items
            delegate: ListRow {
                required property var modelData
                readonly property string appIcon: modelData.app.length > 0 && Apps.exists(modelData.app) ? Apps.icon(modelData.app) : ""
                iconSource: appIcon
                icon: "bell"
                iconStyle: appIcon.length > 0 ? "image" : "circle"
                title: modelData.summary.length > 0 ? modelData.summary : modelData.name
                subtitle: (modelData.body.length > 0 ? modelData.body + "\n" : "") + modelData.name + ", " + page.when(modelData.t)
                titleWeight: 500
                minHeight: 66
                chevron: false
                interactive: false
            }
        }
    }

    Note {
        visible: page.on && page.items.length === 0
        text: qsTr("Nothing yet. Notifications show here as they arrive, even after you dismiss them.")
    }
    Note {
        visible: !page.on
        text: qsTr("Turn on history to see notifications you dismissed by mistake.")
    }

    Gap { size: 16 }

    Button {
        visible: page.on && page.items.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("Clear history")
        style: "secondary"
        size: "medium"
        onClicked: page.confirmClear = true
    }

    overlay: [
        ConfirmSheet {
            open: page.confirmClear
            title: qsTr("Clear notification history?")
            body: qsTr("Everything in it is deleted from this phone.")
            confirmText: qsTr("Clear")
            onConfirmed: {
                Sys.writeFile(page.file, "", true)
                page.confirmClear = false
                page.load()
            }
            onCancelled: page.confirmClear = false
        }
    ]
}
