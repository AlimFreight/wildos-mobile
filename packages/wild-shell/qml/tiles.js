.pragma library

// The pull-down's tiles (Controls, Shade and EditControls boards): label
// and line glyph on the 24 grid. What each does is in ControlTile.qml.
var TILES = {
    wifi: { label: "Wi-Fi", glyph: "M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0M2 9a15 15 0 0 1 20 0M12 18.5a1 1 0 1 1 0 2a1 1 0 1 1 0 -2z" },
    bluetooth: { label: "Bluetooth", glyph: "M7 7l10 10-5 5V2l5 5L7 17" },
    quiet: { label: "Quiet", glyph: "M21 12.8A9 9 0 1 1 11.2 3a7 7 0 0 0 9.8 9.8z" },
    torch: { label: "Torch", glyph: "M18 6c0 2-2 2-2 4v10a2 2 0 0 1-2 2h-4a2 2 0 0 1-2-2V10c0-2-2-2-2-4V2h12zM6 6h12" },
    camera: { label: "Camera", glyph: "M23 7l-7 5 7 5V7zM3 5h11a2 2 0 0 1 2 2v10a2 2 0 0 1 -2 2h-11a2 2 0 0 1 -2 -2v-10a2 2 0 0 1 2 -2z" },
    mic: { label: "Mic", glyph: "M12 2h0a3 3 0 0 1 3 3v6a3 3 0 0 1 -3 3h-0a3 3 0 0 1 -3 -3v-6a3 3 0 0 1 3 -3zM5 10a7 7 0 0 0 14 0M12 17v4M8 21h8" },
    location: { label: "Location", glyph: "M12 22s-7-6.1-7-12a7 7 0 0 1 14 0c0 5.9-7 12-7 12zM12 7.5a2.5 2.5 0 1 1 0 5a2.5 2.5 0 1 1 0 -5z" },
    hotspot: { label: "Hotspot", glyph: "M12 10a2 2 0 1 1 0 4a2 2 0 1 1 0 -4zM16.2 7.8a6 6 0 0 1 0 8.4M7.8 16.2a6 6 0 0 1 0-8.4M19 5a10 10 0 0 1 0 14M5 19A10 10 0 0 1 5 5" },
    data: { label: "Data", glyph: "M7 20V8M3 12l4-4 4 4M17 4v12M13 12l4 4 4-4" },
    rotate: { label: "Rotate", glyph: "M21 12a9 9 0 1 1-3-6.7L21 8M21 3v5h-5M10 9h4a1 1 0 0 1 1 1v5a1 1 0 0 1 -1 1h-4a1 1 0 0 1 -1 -1v-5a1 1 0 0 1 1 -1z" },
    airplane: { label: "Aeroplane", glyph: "M10.5 21l1.5-1 1.5 1V17l7 2v-2l-7-4.5V5a1.5 1.5 0 0 0-3 0v7.5L3 17v2l7.5-2z" },
    cast: { label: "Cast", glyph: "M2 16.1A5 5 0 0 1 5.9 20M2 12.05A9 9 0 0 1 9.95 20M2 8V6a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-6M2 20h.01" },
    saver: { label: "Saver", glyph: "M4 7h14a2 2 0 0 1 2 2v6a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-6a2 2 0 0 1 2 -2zM22 11v2M7 10v4M11 10v4" },
    night: { label: "Night light", glyph: "M12 3v1M12 20v1M4.2 4.2l.7.7M19.1 19.1l.7.7M3 12h1M20 12h1M12 8a4 4 0 1 1 0 8a4 4 0 1 1 0 -8z" },
    // The filled centre drawn as two close rings, as the glyph is stroked.
    record: { label: "Record", glyph: "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0 -18zM12 9a3 3 0 1 1 0 6a3 3 0 1 1 0 -6zM12 10.5a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3z" },
    scan: { label: "Scan code", glyph: "M3 7V5a2 2 0 0 1 2-2h2M17 3h2a2 2 0 0 1 2 2v2M21 17v2a2 2 0 0 1-2 2h-2M7 21H5a2 2 0 0 1-2-2v-2M7 12h10" }
}

// Camera, microphone and location are permissions: amber when allowed.
var PRIVACY = { camera: true, mic: true, location: true }

function label(id) { return TILES[id] ? TILES[id].label : id }
function glyph(id) { return TILES[id] ? TILES[id].glyph : "" }
function privacy(id) { return PRIVACY[id] === true }
