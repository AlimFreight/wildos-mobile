import QtCore
import QtQuick

// The look from Settings (style.conf), followed live. AppWindow uses it;
// an app on a plain Window can use FollowStyle, which also hands it to
// Theme. Outside the phone (a preview, a sandbox without the file) the
// defaults stay. No properties are declared on the Settings object, so it
// never writes.
QtObject {
    id: read
    property string accent: ""
    property bool reducedMotion: false
    property real motionScale: 1
    property real textScale: 1
    property real displayScale: 1
    property bool boldText: false
    property bool showPasswords: false
    property bool layoutBounds: false
    property bool selectToSpeak: false
    property bool captions: false
    property real captionScale: 1
    property bool dark: true
    property string font: "Albert Sans"

    function truthy(v) { return v === true || v === "true" }
    function reload() {
        style.sync()
        accent = String(style.value("accent", ""))
        textScale = Math.max(0.85, Math.min(1.3, Number(style.value("textScale", 1)) || 1))
        font = String(style.value("font", "albert")) === "atkinson" ? "Atkinson Hyperlegible" : "Albert Sans"
        displayScale = Math.max(0.85, Math.min(1.2, Number(style.value("displayScale", 1)) || 1))
        const m = Number(style.value("motionScale", 1))
        motionScale = isNaN(m) ? 1 : Math.max(0, Math.min(2, m))
        // a11y/reduceMotion is the documented key; reduceMotion is what
        // this read before, so an older file still counts.
        reducedMotion = truthy(style.value("a11y/reduceMotion", style.value("reduceMotion", false)))
        boldText = truthy(style.value("a11y/boldText", false))
        showPasswords = truthy(style.value("a11y/showPasswords", false))
        selectToSpeak = truthy(style.value("a11y/selectToSpeak", false))
        captions = truthy(style.value("a11y/captions", false))
        captionScale = ({ small: 0.8, medium: 1, large: 1.3 })[style.value("a11y/captionSize", "medium")] || 1
        layoutBounds = truthy(style.value("dev/on", false)) && truthy(style.value("dev/layoutBounds", false))
        // auto is resolved by the shell, which writes what it stands at now
        // as appearanceNow at sunset and sunrise.
        const look = String(style.value("appearance", "dark"))
        dark = look === "light" ? false : look === "auto" ? String(style.value("appearanceNow", "dark")) !== "light" : true
    }

    property Settings style: Settings {
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/wildos/style.conf"
    }
    // Settings saves through QSettings, which writes a new file and renames
    // it into place; the folder's listing sees that, where a watch on the
    // file itself is lost with the old one. Created from the file, so an
    // image without the folder model still runs its apps, only without
    // live changes.
    property QtObject watch: null
    Component.onCompleted: {
        reload()
        const c = Qt.createComponent(Qt.resolvedUrl("StyleWatch.qml"))
        if (c.status === Component.Ready) {
            watch = c.createObject(null)
            watch.changed.connect(reload)
        }
    }
}
