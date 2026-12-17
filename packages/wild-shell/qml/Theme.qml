pragma Singleton
import QtQuick
import WildShell.Backend

// Design tokens from the canvas. Sizes are written in design points (the
// canvas is 390 wide) and scaled to the screen with u().
//
// The boards draw dark only; the light set is derived from them, the same
// as Wild.Ui's (see its Theme): ink and ground swapped, every text tone at
// WCAG AA or better on the surfaces it sits on. Panels, sheets, menus and
// home's widgets follow the theme. What sits straight on the wallpaper
// (home's labels, the lock screen, recent apps, the power menu) keeps the
// boards' dark look in both and takes the wall* tokens.
QtObject {
    id: theme

    // Settings > Display > Dark theme (style.conf appearance; auto follows
    // sunset and sunrise, worked out in Main.qml).
    readonly property bool dark: Style.dark
    // Settings > Accessibility > Bold text: every weight two steps heavier,
    // as in Wild.Ui.
    readonly property bool boldText: Style.boldText
    // Albert Sans weights (build brief, type scale): titles and labels 550,
    // row titles and buttons 480, body 400, big numbers 200 to 300, nothing
    // above 600. Font.Bold, DemiBold and Medium land on 600, 550 and 480.
    // Bold text (accessibility) adds two steps, the one place past 600.
    function weight(w) {
        const m = w >= 700 ? 600 : w >= 600 ? 550 : w >= 500 ? 480 : w
        return boldText ? Math.min(800, m + 200) : m
    }
    // Battery saver (power-profiles-daemon's power-saver): the shell cuts its
    // own cost while it is on.
    readonly property bool saver: QuickSettings.powerSaver

    function luminance(c) {
        const f = x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4)
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
    }
    function contrast(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }
    // The accent's own hue, darkened until it reaches `ratio` on `ground`.
    function deepen(c, ground, ratio) {
        const h = Math.max(0, c.hslHue), s = Math.min(c.hslSaturation, 0.8)
        let l = c.hslLightness
        let out = Qt.hsla(h, s, l, 1)
        while (l > 0 && contrast(out, ground) < ratio) {
            l -= 0.02
            out = Qt.hsla(h, s, Math.max(0, l), 1)
        }
        return out
    }
    function ink(a) { return Qt.rgba(15 / 255, 17 / 255, 21 / 255, a) }

    property real screenWidth: 390
    readonly property real scale: screenWidth / 390 * Style.displayScale
    function u(v) { return Math.round(v * scale * 2) / 2 }
    // Controls are rounded squares, never circles: the corner follows the
    // control's size in board points (22 at 70 and up, 16 at 50 to 69, 12
    // at 40 to 49, 10 below). Circles stay for the fingerprint sensor, the
    // camera shutter, avatars and colour swatches only.
    function shapeRadius(size) { return size >= 70 ? 22 : size >= 50 ? 16 : size >= 40 ? 12 : 10 }
    // The same corner for a control measured in pixels.
    function cornerFor(px) { return u(shapeRadius(px / scale)) }

    // The accent: the swatch picked in Wallpaper and style, one flat colour
    // (Glacier until one is picked). The same tokens as Wild.Ui's Theme, so
    // the shell and the apps read as one surface.
    readonly property color glacier: "#8fb4ff"
    readonly property color accent: Style.accentColour
    readonly property color accentInk: "#0f1530"
    readonly property color wallAccentText: Qt.tint(accent, Qt.rgba(1, 1, 1, 0.45))
    readonly property color accentText: dark ? wallAccentText : deepen(accent, surface2, 4.5)
    // Thin accent strokes and rings: 3:1 on the page.
    readonly property color accentStrong: dark ? accent : deepen(accent, surface0, 3)
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.12 : 0.2)
    readonly property color accentBorder: dark ? Qt.rgba(accent.r, accent.g, accent.b, 0.28)
                                               : Qt.rgba(accentStrong.r, accentStrong.g, accentStrong.b, 0.35)
    readonly property color accent0: accent
    readonly property color accent1: accent
    readonly property color accent2: accent

    // Surfaces tinted by the accent: Glacier's tokens moved by 7% (12% for
    // the line) of the accent's difference from Glacier.
    function tinted(token, k) {
        const c = Qt.color(token)
        return Qt.rgba(c.r + (accent.r - glacier.r) * k, c.g + (accent.g - glacier.g) * k,
                       c.b + (accent.b - glacier.b) * k, 1)
    }
    // The boards' dark tones, for the wallpaper side of the shell.
    readonly property color wallSurface0: tinted("#0f1115", 0.07)
    readonly property color wallSurface1: tinted("#16181d", 0.07)
    readonly property color wallSurface2: tinted("#1c1f25", 0.07)
    readonly property color wallSurface3: tinted("#24272d", 0.07)
    readonly property color wallLine: tinted("#2d3038", 0.12)
    readonly property color wallCard: "#1a1d23"
    readonly property color wallControlFill: Qt.rgba(1, 1, 1, 0.08)
    readonly property color wallSkeleton: "#45474b"
    readonly property color wallText: "#ffffff"
    readonly property color wallTextSecondary: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.72)

    // Light: a pale grey ground with white cards on it, tiles and pressed
    // rows a step darker.
    readonly property color surface0: dark ? wallSurface0 : tinted("#f3f4f7", 0.07)
    readonly property color surface1: dark ? wallSurface1 : "#ffffff"
    readonly property color surface2: dark ? wallSurface2 : tinted("#eaecf0", 0.07)
    readonly property color surface3: dark ? wallSurface3 : tinted("#dfe2e7", 0.07)
    readonly property color line: dark ? wallLine : tinted("#d5d8de", 0.12)

    readonly property color bgApp: surface0
    // Under the wallpaper while it loads: the wallpaper side, so dark.
    readonly property color bgWallUnder: wallSurface0
    readonly property color bgSheet: surface1
    readonly property color surface4: surface3
    readonly property color folder: surface2
    readonly property color wallFolder: wallSurface2
    // Cards: one flat tone, no border, no shadow.
    readonly property color card: dark ? wallCard : "#ffffff"
    // A button that used to be an outline: 8% white, no border.
    readonly property color controlFill: dark ? wallControlFill : ink(0.06)
    // A pressed control's fill, a step past controlFill.
    readonly property color controlPressed: dark ? Qt.rgba(1, 1, 1, 0.14) : ink(0.12)
    // Tiles and action buttons in notifications and the quick controls.
    readonly property color tileOff: dark ? "#2a2e36" : "#e1e4e9"
    readonly property color tilePressed: dark ? "#353a44" : "#d3d7de"
    readonly property color border: line
    readonly property color borderSubtle: line
    readonly property color skeleton: dark ? wallSkeleton : "#c9ccd2"
    // Ink at 66% on light is 5.4:1 on surface 3 and up.
    readonly property color textPrimary: dark ? wallText : "#0f1115"
    readonly property color textSecondary: dark ? wallTextSecondary : ink(0.66)
    readonly property color textBody: dark ? Qt.rgba(1, 1, 1, 0.88) : ink(0.86)
    readonly property color textOnLight: "#141618"
    readonly property color textDestructive: dark ? "#ff8f87" : "#b3261e"
    // Ink on a textPrimary fill (the play button).
    readonly property color onPrimary: dark ? textOnLight : "#ffffff"
    // The pull-down's translucent tone for its tiles, sliders and header
    // buttons, over the dimmed (or, light, washed out) wallpaper.
    readonly property color panelTile: dark ? Qt.rgba(28 / 255, 31 / 255, 37 / 255, 0.8) : Qt.rgba(1, 1, 1, 0.82)
    // The pull-down's ground: the wallpaper at 30% on black, or at 22% on
    // the light ground.
    readonly property color panelGround: dark ? "#000000" : surface0
    readonly property real panelWallOpacity: dark ? 1 : 0.22
    readonly property real panelWallBrightness: dark ? 0.3 : 1
    // Notification cards, and the next one peeking out under a stack.
    readonly property color noteCard: dark ? Qt.rgba(26 / 255, 29 / 255, 35 / 255, 0.9) : Qt.rgba(1, 1, 1, 0.94)
    readonly property color notePeek: dark ? Qt.rgba(26 / 255, 29 / 255, 35 / 255, 0.6) : Qt.rgba(1, 1, 1, 0.6)
    // The app name and time on a notification; ink at 62% is 4.8:1.
    readonly property color textMeta: dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6) : ink(0.62)
    // A ring or track behind a progress arc.
    readonly property color track: dark ? Qt.rgba(1, 1, 1, 0.18) : ink(0.12)
    // A sheet over a scrim (Add widget, the permission prompt), and the rows
    // in it.
    readonly property color sheet: dark ? "#121316" : "#ffffff"
    readonly property color sheetEdge: dark ? "#25272a" : line
    readonly property color sheetRow: dark ? "#1b1c20" : surface2
    readonly property color dialog: dark ? "#1b1d1f" : "#ffffff"
    // A dot, a grabber or a page marker that is not the current one.
    readonly property color textFaint: dark ? Qt.rgba(1, 1, 1, 0.35) : ink(0.3)
    readonly property color shield: dark ? "#9fb8ff" : "#3a62c8"
    readonly property color privacyOn: "#ffcf7a"
    readonly property color privacyOnText: "#2a1a00"
    readonly property color privacyOnBorder: "#ffe2a8"

    // Type: the Phone scale in tokens.json, and no size outside it.
    // Albert Sans, or Atkinson Hyperlegible as setup or Settings chose.
    readonly property string fontUi: Style.font
    readonly property string fontClock: fontUi
    readonly property var typeScale: [11, 12, 13, 14, 15, 16, 17, 20, 22, 28, 34]

    // Frosted materials, each for one use: thin (home search, chips, small
    // floating controls), regular (notifications, pulldown, lock screen
    // cards), thick (full sheets and menus over busy content). Blur in
    // design points, saturation as a factor.
    readonly property var materialThin: ({ blur: 20, saturation: 1.5, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.55) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.7) })
    readonly property var materialRegular: ({ blur: 30, saturation: 1.6, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.62) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.78) })
    readonly property var materialThick: ({ blur: 50, saturation: 1.5, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.78) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.88) })

    function iconStroke(size) { return size < 20 ? 2.0 : 1.8 }
    readonly property real pressScale: 0.94
    readonly property var shapeCurve: [0.34, 1.56, 0.64, 1, 1, 1]

    // Motion: one curve for every spatial move.
    readonly property var curve: [0.32, 0.72, 0, 1, 1, 1]
    readonly property bool reducedMotion: System.reducedMotion
    // Settings > System > Developer options > Animation scale. Battery saver
    // shortens timed moves too: fewer frames drawn for each one.
    function ms(v) { return reducedMotion ? 0 : v * Style.motionScale * (saver ? 0.6 : 1) }
    readonly property int moveMs: ms(560)
    readonly property int fadeMs: ms(380)
    readonly property int sheetFadeMs: ms(300)
    readonly property int lockMs: ms(620)
    readonly property int pushMs: ms(520)
    // A gesture's ending that is timed rather than thrown (the window
    // carried into its card in recent apps; the thrown ones are
    // LiveWindow.throwTo). Android settles these in 270 to 370 ms
    // (measured on a OnePlus 6T); at moveMs the window was still creeping
    // in for a quarter second after it looked done.
    readonly property int gestureMs: ms(340)

    // The lock screen unlocks after this much upward drag (design points).
    readonly property real unlockDistance: 110
    // Holding the home bar this long opens Recent apps.
    // A long press (Settings > Accessibility > Touch and hold delay);
    // gestures keep their own fixed hold (gestureHoldMs).
    readonly property int holdMs: Math.round(Style.holdSeconds * 1000)
    readonly property int gestureHoldMs: 380
    // The bottom gesture area, the full width: a swipe home may start
    // anywhere in it, not only on the pill (Android's is 24 to 32 dp).
    readonly property real barTouch: u(32)

    // Board v3: pills became rounded rectangles. Buttons, fields and chips
    // 14, cards, grouped lists, large tiles and album art 22, the
    // pull-down's square tiles 16. Round buttons stay circles.
    readonly property real radiusControl: u(14)
    readonly property real radiusTile: u(16)
    readonly property real radiusCard: u(22)
}
