.pragma library

// "2 min", "3 h", "Mon", "12 Nov": how long ago, as short as the rows allow.
function ago(ms) {
    if (!ms) return ""
    const then = new Date(ms)
    const s = (Date.now() - ms) / 1000
    if (s < 60) return qsTr("now")
    if (s < 3600) return qsTr("%1 min").arg(Math.floor(s / 60))
    if (s < 86400) return qsTr("%1 h").arg(Math.floor(s / 3600))
    if (s < 6 * 86400) return then.toLocaleDateString(Qt.locale(), "ddd")
    return then.toLocaleDateString(Qt.locale(), "d MMM")
}

// "open 2 h": how long a session has been open.
function open(date) {
    if (!date || isNaN(date.getTime())) return ""
    const s = (Date.now() - date.getTime()) / 1000
    if (s < 60) return qsTr("open now")
    if (s < 3600) return qsTr("open %1 min").arg(Math.floor(s / 60))
    if (s < 86400) return qsTr("open %1 h").arg(Math.floor(s / 3600))
    return qsTr("open %1 d").arg(Math.floor(s / 86400))
}

// A folder as the status line shows it: "~/" for home, "~/projects" below it.
function folder(path, home) {
    if (!path) return "~/"
    if (path === home) return "~/"
    if (path.indexOf(home + "/") === 0) return "~" + path.slice(home.length)
    return path
}
