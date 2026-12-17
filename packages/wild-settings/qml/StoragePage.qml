import QtQuick
import Wild.Ui
import WildSettings.Backend

// Storage: how full the phone is and what takes the space, measured with
// du in the user's folders; the system is whatever is left. Free-up
// actions empty the cache and the trash, or lead to the apps.
Page {
    id: page
    title: qsTr("Storage")

    property var disk: ({ total: 0, free: 0 })
    property var sizes: ({})
    property bool measuring: false
    property string confirm: ""

    readonly property string home: Sys.home()
    readonly property var categories: [
        { key: "apps", title: qsTr("Apps"), color: "#8faaff", paths: [Sys.dataDir() + "/wildos/apps"] },
        { key: "photos", title: qsTr("Photos and videos"), color: "#ffab8f", paths: [home + "/Pictures", home + "/Videos", home + "/DCIM"] },
        { key: "music", title: qsTr("Music and audio"), color: "#c58ee0", paths: [home + "/Music", home + "/Recordings"] },
        { key: "docs", title: qsTr("Documents and downloads"), color: "#7fd99a", paths: [home + "/Documents", home + "/Downloads"] },
        { key: "data", title: qsTr("App data"), color: "#ffcf7a", paths: [Sys.configDir(), Sys.dataDir()] },
        { key: "cache", title: qsTr("Cache"), color: "#6fd3e0", paths: [home + "/.cache"] },
        { key: "trash", title: qsTr("Trash"), color: "#ff8f87", paths: [Sys.dataDir() + "/Trash"] }
    ]

    function measure() {
        disk = Sys.disk(home)
        measuring = true
        const all = []
        for (const c of categories) for (const p of c.paths) all.push(p)
        // One du per folder: du counts a folder once across its arguments.
        Sys.start("sh", ["-c", "for p; do du -s -B1 \"$p\" 2>/dev/null; done", "sh"].concat(all), r => {
            const by = {}
            for (const line of r.out.split("\n")) {
                const m = line.match(/^(\d+)\s+(.+)$/)
                if (m) by[m[2]] = parseInt(m[1])
            }
            const s = {}
            for (const c of categories) s[c.key] = c.paths.reduce((sum, p) => sum + (by[p] || 0), 0)
            // App data is measured from ~/.local/share, which also holds
            // apps and the trash; count those once.
            s.data = Math.max(0, s.data - s.apps - s.trash)
            sizes = s
            measuring = false
        })
    }
    Component.onCompleted: measure()
    refreshable: true
    onRefresh: { measure(); refreshing = false }

    readonly property real used: disk.total - disk.free
    readonly property real userTotal: Object.keys(sizes).reduce((a, k) => a + sizes[k], 0)
    readonly property real system: Math.max(0, used - userTotal)

    Gap { size: 16 }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: col.height + 2 * Theme.u(20)
        radius: Theme.u(Theme.radiusCard)
        color: Theme.card

        Column {
            id: col
            x: Theme.u(20)
            y: Theme.u(20)
            width: parent.width - 2 * x
            spacing: Theme.u(12)
            Row {
                spacing: Theme.u(8)
                Label {
                    id: usedLabel
                    text: Sys.size(page.used)
                    size: 34
                    weight: 600
                    tracking: -0.02
                }
                Label {
                    anchors.baseline: usedLabel.baseline
                    text: qsTr("used of %1").arg(Sys.size(page.disk.total))
                    size: 15
                    color: Theme.textSecondary
                }
            }
            Rectangle {
                id: bar
                width: parent.width
                height: Theme.u(12)
                radius: Theme.u(6)
                color: Theme.switchOff
                clip: true
                Row {
                    height: parent.height
                    Repeater {
                        model: page.categories
                        delegate: Rectangle {
                            required property var modelData
                            height: bar.height
                            width: page.disk.total > 0 ? bar.width * (page.sizes[modelData.key] || 0) / page.disk.total : 0
                            color: modelData.color
                        }
                    }
                    Rectangle {
                        height: bar.height
                        width: page.disk.total > 0 ? bar.width * page.system / page.disk.total : 0
                        color: "#9aa0aa"
                    }
                }
            }
            Label {
                text: qsTr("%1 free").arg(Sys.size(page.disk.free))
                size: 15
                color: Theme.textSecondary
            }
        }
    }

    Heading { text: page.measuring ? qsTr("Measuring") : qsTr("What takes the space") }

    Group {
        Repeater {
            model: page.categories
            delegate: ListRow {
                required property var modelData
                title: modelData.title
                value: page.sizes[modelData.key] !== undefined ? Sys.size(page.sizes[modelData.key]) : ""
                iconStyle: "none"
                chevron: modelData.key === "apps"
                interactive: modelData.key === "apps"
                minHeight: 52
                onClicked: page.pageStack.push(Qt.resolvedUrl("AppsPage.qml"))
                Rectangle {
                    width: Theme.u(12)
                    height: width
                    radius: Theme.u(3)
                    color: modelData.color
                }
            }
        }
        ListRow {
            title: qsTr("System and Wild OS")
            value: Sys.size(page.system)
            iconStyle: "none"
            chevron: false
            interactive: false
            minHeight: 52
            Rectangle { width: Theme.u(12); height: width; radius: Theme.u(3); color: "#9aa0aa" }
        }
    }

    Heading { text: qsTr("Free up space") }

    Group {
        GlyphRow {
            objectName: "storage-cache"
            icon: "trash"
            title: qsTr("Clear cache")
            subtitle: qsTr("%1 apps can make again when needed").arg(Sys.size(page.sizes.cache || 0))
            enabled: (page.sizes.cache || 0) > 0
            onClicked: page.confirm = "cache"
        }
        GlyphRow {
            objectName: "storage-trash"
            icon: "trash"
            title: qsTr("Empty trash")
            subtitle: qsTr("%1 of deleted files").arg(Sys.size(page.sizes.trash || 0))
            enabled: (page.sizes.trash || 0) > 0
            onClicked: page.confirm = "trash"
        }
        GlyphRow {
            icon: "apps"
            title: qsTr("Remove apps you don't use")
            subtitle: qsTr("%1 in apps").arg(Sys.size(page.sizes.apps || 0))
            onClicked: page.pageStack.push(Qt.resolvedUrl("AppsPage.qml"))
        }
    }

    overlay: [
        ConfirmSheet {
            open: page.confirm.length > 0
            title: page.confirm === "cache" ? qsTr("Clear the cache?") : qsTr("Empty the trash?")
            body: page.confirm === "cache" ? qsTr("Apps may start a little slower the first time while they rebuild what they need.")
                                           : qsTr("Files in the trash are deleted for good.")
            confirmText: page.confirm === "cache" ? qsTr("Clear") : qsTr("Empty")
            onConfirmed: {
                Sys.emptyDir(page.confirm === "cache" ? page.home + "/.cache" : Sys.dataDir() + "/Trash")
                page.confirm = ""
                page.measure()
            }
            onCancelled: page.confirm = ""
        }
    ]
}
