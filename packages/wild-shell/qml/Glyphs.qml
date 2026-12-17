pragma Singleton
import QtQuick

// Line glyphs from the design, as SVG path data on a 24 unit grid.
// Circles and rectangles are written as paths so one Shape draws them.
QtObject {
    readonly property string wifi: "M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0M2 9a15 15 0 0 1 20 0M12 18.5a1 1 0 1 1 0 2a1 1 0 1 1 0 -2z"
    readonly property string lock: "M6 11h12a2 2 0 0 1 2 2v7a2 2 0 0 1 -2 2h-12a2 2 0 0 1 -2 -2v-7a2 2 0 0 1 2 -2zM8 11V7a4 4 0 0 1 8 0v4"
    readonly property string torch: "M18 6c0 2-2 2-2 4v10a2 2 0 0 1-2 2h-4a2 2 0 0 1-2-2V10c0-2-2-2-2-4V2h12zM6 6h12"
    readonly property string camera: "M23 19a2 2 0 0 1-2 2H3a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h4l2-3h6l2 3h4a2 2 0 0 1 2 2zM12 9a4 4 0 1 1 0 8a4 4 0 1 1 0 -8z"
    readonly property string bluetooth: "M7 7l10 10-5 5V2l5 5L7 17"
    readonly property string moon: "M21 12.8A9 9 0 1 1 11.2 3a7 7 0 0 0 9.8 9.8z"
    readonly property string rotate: "M21 12a9 9 0 1 1-3-6.7L21 8M21 3v5h-5M10 9h4a1 1 0 0 1 1 1v5a1 1 0 0 1 -1 1h-4a1 1 0 0 1 -1 -1v-5a1 1 0 0 1 1 -1z"
    readonly property string hotspot: "M12 10a2 2 0 1 1 0 4a2 2 0 1 1 0 -4zM16.2 7.8a6 6 0 0 1 0 8.4M7.8 16.2a6 6 0 0 1 0-8.4M19 5a10 10 0 0 1 0 14M5 19A10 10 0 0 1 5 5"
    readonly property string sun: "M12 8a4 4 0 1 1 0 8a4 4 0 1 1 0 -8zM12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"
    readonly property string speaker: "M11 5L6 9H2v6h4l5 4zM15.5 8.5a5 5 0 0 1 0 7M19 5a10 10 0 0 1 0 14"
    readonly property string shield: "M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z"
    readonly property string search: "M11 4a7 7 0 1 1 0 14a7 7 0 1 1 0 -14zM21 21l-4.3-4.3"
    readonly property string arrow: "M5 12h14M13 6l6 6-6 6"
    readonly property string close: "M6 6l12 12M18 6L6 18"
    readonly property string backspace: "M21 5H9l-6 7 6 7h12a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1zM17 9l-5 6M12 9l5 6"
    readonly property string back: "M15 18l-6-6 6-6"
    readonly property string power: "M12 3v9M6.3 6.8a8 8 0 1 0 11.4 0"
}
