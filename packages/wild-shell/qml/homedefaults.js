.pragma library

// Home as it first appears (Home board, laid out as Android's launcher):
// the dock holds the four everyday apps, page one the rest of the set. The
// first installed match for each slot is used; slots with nothing
// installed are left out. Home shows this until the user arranges it, so
// apps added to the image later still land on home.
// Wild OS's own apps come first; the upstream ones stand in where ours are
// not installed.
var DOCK = [
    ["org.wildos.Phone", "org.gnome.Calls"],
    ["org.wildos.Messages", "sm.puri.Chatty", "org.gnome.Chatty"],
    ["org.wildos.Browser", "firefox-esr", "org.gnome.Epiphany"],
    ["org.wildos.Camera", "org.gnome.Snapshot", "me.gapixels.Megapixels", "org.postmarketos.Megapixels"]
]
var SLOTS = [
    ["org.wildos.Photos", "org.gnome.Loupe"],
    ["org.gnome.Geary"],
    ["org.gnome.Lollypop"],
    ["org.gnome.Maps"],
    ["org.wildos.Contacts", "org.gnome.Contacts"],
    ["org.wildos.Store"],
    ["org.wildos.Settings", "org.gnome.Settings", "gnome-control-center"]
]
var DOCK_SIZE = 4

// Apps a Wild OS app replaces: when the old one goes, its place on home
// goes to the new one rather than being left empty.
var SUCCESSORS = {
    "org.gnome.Epiphany": "org.wildos.Browser",
    "firefox-esr": "org.wildos.Browser"
}

// What a removed app's cell holds now: its successor if that is installed
// and not already in the dock (taken out of the pages if it is there, as
// moving it would), otherwise nothing.
function successor(id, apps, inDock) {
    var next = SUCCESSORS[id]
    return next && apps.installed(next) && !inDock(next) ? next : ""
}

function firstInstalled(slots, apps) {
    var out = []
    for (var i = 0; i < slots.length; i++) {
        var found = slots[i].filter(function (id) { return apps.installed(id) })[0]
        if (found) out.push(found)
    }
    return out
}

// Home's pages as saved, or the default grid. `apps` is the Apps backend.
function pages(layout, apps) {
    if (layout.saved) return layout.pages.map(function (p) { return p.slice() })
    return [firstInstalled(SLOTS, apps)]
}

// The dock as saved, or the usual four. Always DOCK_SIZE cells, "" empty.
function dock(layout, apps) {
    var cells = layout.dockSaved ? layout.dock.slice() : firstInstalled(DOCK, apps)
    while (cells.length < DOCK_SIZE) cells.push("")
    return cells.slice(0, DOCK_SIZE)
}
