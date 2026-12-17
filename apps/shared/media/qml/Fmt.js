.pragma library

// Numbers and times the way people say them: 4:05, 1.2M views, 3 days ago.

function duration(seconds) {
    if (seconds === undefined || seconds === null || isNaN(seconds) || seconds < 0) return ""
    seconds = Math.floor(seconds)
    const h = Math.floor(seconds / 3600)
    const m = Math.floor((seconds % 3600) / 60)
    const s = seconds % 60
    const ss = (s < 10 ? "0" : "") + s
    if (h > 0) return h + ":" + (m < 10 ? "0" : "") + m + ":" + ss
    return m + ":" + ss
}

function count(n) {
    if (n === undefined || n === null) return ""
    if (n >= 1e9) return (n / 1e9).toFixed(n >= 1e10 ? 0 : 1).replace(/\.0$/, "") + "B"
    if (n >= 1e6) return (n / 1e6).toFixed(n >= 1e7 ? 0 : 1).replace(/\.0$/, "") + "M"
    if (n >= 1e3) return (n / 1e3).toFixed(n >= 1e4 ? 0 : 1).replace(/\.0$/, "") + "K"
    return String(n)
}

function views(n) {
    if (n === undefined || n === null) return ""
    return n === 1 ? qsTr("1 view") : qsTr("%1 views").arg(count(n))
}

function subscribers(n) {
    if (n === undefined || n === null) return ""
    return n === 1 ? qsTr("1 subscriber") : qsTr("%1 subscribers").arg(count(n))
}

function ago(unixSeconds) {
    if (!unixSeconds) return ""
    const d = Math.max(0, Date.now() / 1000 - unixSeconds)
    if (d < 3600) return n(Math.max(1, Math.floor(d / 60)), qsTr("%1 minute ago"), qsTr("%1 minutes ago"))
    if (d < 86400) return n(Math.floor(d / 3600), qsTr("%1 hour ago"), qsTr("%1 hours ago"))
    if (d < 86400 * 7) return n(Math.floor(d / 86400), qsTr("%1 day ago"), qsTr("%1 days ago"))
    if (d < 86400 * 31) return n(Math.floor(d / 86400 / 7), qsTr("%1 week ago"), qsTr("%1 weeks ago"))
    if (d < 86400 * 365) return n(Math.floor(d / 86400 / 30), qsTr("%1 month ago"), qsTr("%1 months ago"))
    return n(Math.floor(d / 86400 / 365), qsTr("%1 year ago"), qsTr("%1 years ago"))
}

function bytes(n) {
    if (!n) return "0 MB"
    if (n >= 1e9) return (n / 1e9).toFixed(1) + " GB"
    return Math.max(0.1, n / 1e6).toFixed(n >= 1e7 ? 0 : 1) + " MB"
}

function join(parts) {
    return parts.filter(p => p !== undefined && p !== null && String(p).length > 0).join(" · ")
}

// What went wrong, in words, from the engine's error kind.
function problem(kind) {
    switch (kind) {
    case "network": return qsTr("No connection. Check Wi-Fi or mobile data.")
    case "notfound": return qsTr("This is no longer on YouTube.")
    case "age": return qsTr("YouTube only shows this to signed-in adults.")
    case "region": return qsTr("YouTube does not show this in your country.")
    case "paid": return qsTr("This needs a paid YouTube membership.")
    case "unavailable": return qsTr("YouTube says this is unavailable.")
    case "extraction": return qsTr("YouTube changed something. An update to the app will fix it.")
    default: return qsTr("Something went wrong. Try again.")
    }
}

// "1 song" or "12 songs": one and many each hold %1 for the number. (No
// translation files ship yet, so qsTr's %n plurals would show "song(s)".)
function n(count, one, many) {
    count = count || 0
    return (count === 1 ? one : many).arg(count)
}
