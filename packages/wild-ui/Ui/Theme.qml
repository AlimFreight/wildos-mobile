pragma Singleton
import QtQuick

// The app design language from the design canvas. Sizes are design points
// on the 390 wide canvas; u() scales them to the window, fs() also applies
// the user's text size. Colours match wild-shell's Theme so apps and shell
// read as one surface.
//
// The boards draw dark only. The light set is derived from them: the same
// roles with ink and ground swapped, every text tone checked for WCAG AA
// (4.5:1) on the surfaces it sits on.
QtObject {
    id: theme

    // style.conf appearance, which AppWindow follows: dark or light.
    property bool dark: true
    // Settings > Accessibility > Bold text (style.conf a11y/boldText).
    property bool boldText: false
    // Settings > Security and privacy > Show passwords (style.conf
    // a11y/showPasswords): each letter typed into a password field shows
    // for a moment before it turns into a dot.
    property bool showPasswords: false
    // Settings > Accessibility > Select to speak (a11y/selectToSpeak):
    // Speak in the text selection toolbar.
    property bool selectToSpeak: false
    // Settings > Accessibility > Captions (a11y/captions, a11y/captionSize):
    // video apps show subtitles by default, at this size (1 is medium).
    property bool captions: false
    property real captionScale: 1
    // Albert Sans weights (build brief, type scale): titles and labels 550,
    // row titles and buttons 480, body 400, big numbers 200 to 300, nothing
    // above 600. Font.Bold, DemiBold and Medium land on 600, 550 and 480.
    // Bold text (accessibility) adds two steps, the one place past 600.
    function weight(w) {
        const m = w >= 700 ? 600 : w >= 600 ? 550 : w >= 500 ? 480 : w
        return boldText ? Math.min(800, m + 200) : m
    }

    // WCAG relative luminance and contrast ratio, for picking ink.
    function luminance(c) {
        const f = x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4)
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
    }
    function contrast(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }
    // The same hue, darkened until it reaches `ratio` on `ground`. Every
    // swatch is a pastel that reads at about 2:1 as text on a light page;
    // this is the darker tone of it that passes.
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

    // AppWindow sets this to its width.
    property real screenWidth: 390
    // Display size (style.conf displayScale, Settings > Display > Display
    // size): everything grows or shrinks together, as Android's does.
    property real displayScale: 1
    readonly property real scale: screenWidth / 390 * displayScale
    function u(v) { return Math.round(v * scale * 2) / 2 }
    // The same corner for a control measured in pixels.
    function cornerFor(px) { return u(shapeRadius(px / scale)) }

    // Display and text size (style.conf textScale), 1.0 to 1.3.
    property real textScale: 1.0
    function fs(v) { return Math.round(v * scale * textScale * 2) / 2 }

    // The accent: one flat colour, the swatch picked in Wallpaper and style
    // (style.conf accent, which AppWindow reads). Glacier until one is
    // picked. Every fill that once took the three-colour gradient takes this.
    readonly property color glacier: "#8fb4ff"
    property color accent: glacier
    // Text and icons on an accent fill. Every swatch is light, so one dark
    // ink reads on all of them.
    readonly property color accentInk: "#0f1530"
    // Accent-coloured words: lighter on a dark surface, to hold contrast at
    // small sizes; on a light one the accent's own darker tone. Fills keep
    // the swatch itself in both, with accentInk on them.
    readonly property color accentText: dark ? Qt.tint(accent, Qt.rgba(1, 1, 1, 0.45))
                                             : deepen(accent, surface2, 4.5)
    // Thin accent strokes (a spinner, a refresh arc, a ring): 3:1 on the page.
    readonly property color accentStrong: dark ? accent : deepen(accent, surface0, 3)
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.12 : 0.2)
    readonly property color accentSelected: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.20 : 0.3)
    readonly property color accentBorder: dark ? Qt.rgba(accent.r, accent.g, accent.b, 0.28)
                                               : Qt.rgba(accentStrong.r, accentStrong.g, accentStrong.b, 0.35)
    readonly property color accentBorderStrong: dark ? Qt.rgba(accent.r, accent.g, accent.b, 0.55) : accentStrong
    // The old gradient's three stops, kept so apps built against an earlier
    // platform level still draw: all of them are the accent now.
    readonly property color accent0: accent
    readonly property color accent1: accent
    readonly property color accent2: accent
    readonly property real accentMid: 0.55

    // Surfaces: neutral greys with a faint tint of the accent. The tokens
    // are Glacier's; another accent moves each by 7% of the difference (12%
    // for the line), the Style board's mix() applied to the token itself.
    // Light has a pale grey ground with white cards on it, where dark has
    // the cards lighter than the ground; tiles and pressed rows step darker.
    function tinted(token, k) {
        const c = Qt.color(token)
        return Qt.rgba(c.r + (accent.r - glacier.r) * k, c.g + (accent.g - glacier.g) * k,
                       c.b + (accent.b - glacier.b) * k, 1)
    }
    readonly property color surface0: tinted(dark ? "#0f1115" : "#f3f4f7", 0.07)
    readonly property color surface1: dark ? tinted("#16181d", 0.07) : "#ffffff"
    readonly property color surface2: tinted(dark ? "#1c1f25" : "#eaecf0", 0.07)
    readonly property color surface3: tinted(dark ? "#24272d" : "#dfe2e7", 0.07)
    readonly property color line: tinted(dark ? "#2d3038" : "#d5d8de", 0.12)

    // The earlier names, on the new tones.
    readonly property color bgApp: surface0
    readonly property color bgPage: surface0
    readonly property color bgWallUnder: surface0
    readonly property color bgSheet: surface1
    readonly property color sheetBorder: line
    readonly property color surface2b: surface2
    readonly property color surface4: surface3
    // Cards and grouped-list slabs: one flat tone, no border, no shadow.
    readonly property color card: dark ? "#1a1d23" : "#ffffff"
    // A button that used to be an outline: 8% white, no border (6% ink on
    // light).
    readonly property color controlFill: dark ? Qt.rgba(1, 1, 1, 0.08) : ink(0.06)
    // The flash a pressed control gives (Pressable).
    readonly property color pressWash: dark ? "#ffffff" : "#0f1115"
    // A switch that is off, and a slider's empty track: dark enough on light
    // for the white knob to show against it.
    readonly property color switchTrack: dark ? "#2d3038" : "#bfc4cc"
    readonly property color sliderTrack: dark ? "#2a2e36" : "#dcdfe5"
    // The share sheet's card.
    readonly property color sheetCard: dark ? "#141618" : "#ffffff"
    readonly property color tile: surface2
    readonly property color tileOn: surface3
    readonly property color border: line
    readonly property color borderSubtle: line
    readonly property color divider: line
    readonly property color skeleton: dark ? "#45474b" : "#c9ccd2"
    readonly property color switchOff: surface3

    // Text. Light is ink #0f1115 at the same steps: 66% is 5.4:1 on
    // surface 3 and up, 62% (tertiary) 4.8:1.
    function ink(a) { return Qt.rgba(15 / 255, 17 / 255, 21 / 255, a) }
    readonly property color textPrimary: dark ? "#ffffff" : "#0f1115"
    readonly property color textSecondary: dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.72) : ink(0.66)
    readonly property color textTertiary: dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62) : ink(0.62)
    readonly property color textCardBody: dark ? Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.8) : ink(0.78)
    readonly property color textBody: dark ? Qt.rgba(1, 1, 1, 0.88) : ink(0.86)
    readonly property color textOnLight: "#141618"
    readonly property color textDestructive: dark ? "#ff8f87" : "#b3261e"
    readonly property color textTrust: dark ? "#b9cfff" : accentText

    readonly property color shield: dark ? "#9fb8ff" : "#3a62c8"
    readonly property color privacyOn: "#ffcf7a"
    readonly property color privacyOnText: "#2a1a00"
    readonly property color selection: dark ? accent : accentStrong

    // Type: the Phone scale in tokens.json, and no size outside it.
    // Albert Sans, or Atkinson Hyperlegible where style.conf's font says
    // so (chosen in setup's Make it yours). The clock follows it.
    property string fontUi: "Albert Sans"
    readonly property string fontClock: fontUi
    readonly property var typeScale: [11, 12, 13, 14, 15, 16, 17, 20, 22, 28, 34]
    readonly property int typeLargeTitle: 34   // top-level page titles
    readonly property int typeTitle: 28        // sheet and sub-page titles
    readonly property int typeTitle2: 22       // app bar titles
    readonly property int typeTitle3: 20       // at-a-glance line, card titles
    readonly property int typeHeadline: 17     // weighted rows, dialog titles
    readonly property int typeBody: 16         // row labels, main text
    readonly property int typeCallout: 15      // buttons, secondary rows
    readonly property int typeSubhead: 14      // row values, descriptions
    readonly property int typeFootnote: 13     // icon labels, captions
    readonly property int typeCaption: 12      // timestamps, small print
    readonly property int typeCaption2: 11     // badges, group labels
    // The earlier names, on the scale.
    readonly property int typePageTitle: typeTitle2
    readonly property int typeAppTitle: typeTitle
    readonly property int typeNavTitle: typeHeadline
    readonly property int typeCardTitle: typeTitle3
    readonly property int typeRow: typeBody
    readonly property int typeValue: typeSubhead
    readonly property int typeSection: typeCallout
    readonly property int typeSecondary: typeSubhead
    readonly property int typeCaps: typeFootnote
    readonly property int typeLabel: typeFootnote
    readonly property int typeStatus: typeCallout
    // A size from before the scale, moved to the nearest step on it.
    function onScale(v) {
        let best = typeScale[0]
        for (const s of typeScale) if (Math.abs(s - v) < Math.abs(best - v)) best = s
        return best
    }

    // Frosted materials, each for one use (blur radius in design points,
    // saturation as a factor): thin for the home search bar, chips and small
    // floating controls; regular for notifications, the pulldown and lock
    // screen cards; thick for full sheets and menus over busy content.
    // The light tints are heavier: dark text has to hold over a bright photo.
    readonly property var materialThin: ({ blur: 20, saturation: 1.5, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.55) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.7) })
    readonly property var materialRegular: ({ blur: 30, saturation: 1.6, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.62) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.78) })
    readonly property var materialThick: ({ blur: 50, saturation: 1.5, tint: dark ? Qt.rgba(22 / 255, 24 / 255, 29 / 255, 0.78) : Qt.rgba(246 / 255, 247 / 255, 250 / 255, 0.88) })

    // Line icons: 1.8 at 20 and up, 2.0 below, so small glyphs keep weight.
    function iconStroke(size) { return size < 20 ? 2.0 : 1.8 }

    // Press feedback: buttons and tiles shrink to this while held; shape
    // changes take the effects spring (320 ms, slight overshoot).
    readonly property real pressScale: 0.94
    readonly property int shapeMs: ms(320)
    readonly property var shapeCurve: [0.34, 1.56, 0.64, 1, 1, 1]

    // Spacing
    readonly property int pageMargin: 16
    readonly property int sectionInset: 22
    readonly property int groupPadding: 16
    readonly property int rowGap: 14

    // Radii
    // Board v3: pills became rounded rectangles.
    readonly property int radiusCard: 22
    readonly property int radiusBanner: 14
    readonly property int radiusLarge: 22
    readonly property int radiusTile: 22
    readonly property int radiusChoice: 16
    readonly property int radiusSegments: 14
    readonly property int radiusSegment: 10
    readonly property int radiusControl: 14
    readonly property int radiusSmallButton: 16
    readonly property int radiusLargeButton: 22
    readonly property int radiusIcon: 15
    readonly property int radiusThumb: 14
    readonly property int radiusSheet: 32

    // Controls are rounded squares, never circles: the corner follows the
    // control's size (22 at 70 and up, 16 at 50 to 69, 12 at 40 to 49, 10
    // below), in board points. Circles stay for the fingerprint sensor,
    // the camera shutter, avatars and colour swatches only.
    function shapeRadius(size) { return size >= 70 ? 22 : size >= 50 ? 16 : size >= 40 ? 12 : 10 }

    // Sizes
    readonly property int touchMin: 44
    readonly property int rowMin: 56
    readonly property int statusBar: 34

    // Space at the top and bottom of an app window, in pixels, set by
    // AppWindow. Under wild-shell the status bar (32) and home bar (24) are
    // layer surfaces that already push the window in; the boards' status
    // row is 34 high, so 2 points are left. A preview window draws the
    // whole status row and home indicator itself.
    property real topInset: u(2)
    property real bottomInset: 0

    // Springs (the design brief), damping ratio at a natural frequency in
    // rad/s, mass 1 so stiffness is the frequency squared; the same as the
    // shell's Motion tokens. Soft 0.72 at 15 (4% overshoot, about 0.6 s),
    // bounce 0.52 at 16 (12%, snapping back and presses), panel 0.78 at 14.
    readonly property var springSoft: ({ stiffness: 225, damping: 0.72 })
    readonly property var springBounce: ({ stiffness: 256, damping: 0.52 })
    readonly property var springPanel: ({ stiffness: 196, damping: 0.78 })
    // For Qt's SpringAnimation in a Behavior (fitted to the same overshoot
    // and settling time; see the shell's Motion.qml).
    readonly property var qtSoft: ({ spring: 2.6, damping: 0.272 })
    readonly property var qtBounce: ({ spring: 4.1, damping: 0.266 })
    readonly property var qtPanel: ({ spring: 2.5, damping: 0.288 })
    // Motion: one curve for every spatial move, cubic-bezier(0.32, 0.72, 0, 1).
    readonly property var curve: [0.32, 0.72, 0, 1, 1, 1]
    property bool reducedMotion: false
    // Stretches every duration, like Android's animator duration scale, for
    // checking motion frame by frame (AppWindow sets it).
    property real motionScale: 1
    function ms(v) { return reducedMotion ? 0 : v * motionScale }
    readonly property int pushMs: ms(520)
    readonly property int moveMs: ms(560)
    readonly property int fadeMs: ms(380)
    readonly property int sheetFadeMs: ms(300)
    readonly property int switchMs: ms(250)
    readonly property int pressMs: ms(120)
}
