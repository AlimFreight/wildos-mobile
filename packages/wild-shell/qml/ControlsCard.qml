import QtQuick
import WildShell
import WildShell.Backend

// The pull-down's controls (Controls board; Shade board when expand is 1),
// straight on the dimmed wallpaper with no card behind them: wide tiles two
// across (64 high folded, 60 opened), the brightness and volume sliders,
// and what is playing in a card of its own.
//
// Folded (expand 0) the tiles come in pages of eight with page dots: the
// "First pull" tiles, then the "Expanded only" ones (EditControls). Opened
// (expand 1) they flow in rows, all of them. In between every tile glides
// from its place on its page to its place in the rows, so the card grows
// under the finger.
Rectangle {
    id: card
    property real expand: 0
    signal settingsRequested(string page, point origin)

    color: "transparent"
    implicitHeight: column.y + column.height + Theme.u(12)

    readonly property var tiles: QuickSettings.firstPull.concat(QuickSettings.expandedOnly)
    readonly property real gap: Theme.u(8)
    readonly property real cell: (width - Theme.u(24) - gap) / 2
    readonly property real foldedRow: Theme.u(64) + gap
    readonly property real row: Theme.u(60) + gap

    // Folded pages: chunks of eight first-pull tiles, then the rest.
    readonly property int firstPages: Math.max(1, Math.ceil(QuickSettings.firstPull.length / 8))
    readonly property int pageCount: firstPages + Math.ceil(QuickSettings.expandedOnly.length / 8)
    function foldedSlot(i) {
        const n = QuickSettings.firstPull.length
        const page = i < n ? Math.floor(i / 8) : firstPages + Math.floor((i - n) / 8)
        const s = i < n ? i % 8 : (i - n) % 8
        return { page: page, x: (s % 2) * (cell + gap), y: Math.floor(s / 2) * foldedRow }
    }
    property int page: 0
    property real pageDrag: 0
    readonly property real pageWidth: width - Theme.u(24) + Theme.u(4)
    Behavior on pageDrag {
        enabled: !pager.active
        NumberAnimation { duration: Theme.ms(360); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
    }
    onExpandChanged: if (expand > 0 && page !== 0) { page = 0 }

    readonly property real foldedHeight: 4 * foldedRow - gap + (pageCount > 1 ? gap + Theme.u(6) : 0)
    readonly property real openHeight: Math.max(1, Math.ceil(tiles.length / 2)) * row - gap

    Column {
        id: column
        x: Theme.u(12)
        y: Theme.u(12)
        width: card.width - Theme.u(24)
        spacing: Theme.u(10)

        Item {
            id: grid
            width: parent.width
            height: card.foldedHeight + (card.openHeight - card.foldedHeight) * card.expand
            clip: true

            Repeater {
                model: card.tiles
                ControlTile {
                    required property string modelData
                    required property int index
                    readonly property var folded: card.foldedSlot(index)
                    readonly property real foldedX: folded.x + (folded.page - card.page) * card.pageWidth + card.pageDrag
                    tileId: modelData
                    compact: card.expand
                    width: card.cell
                    x: foldedX + ((index % 2) * (card.cell + card.gap) - foldedX) * card.expand
                    y: folded.y + (Math.floor(index / 2) * card.row - folded.y) * card.expand
                    onSettingsRequested: (page, origin) => card.settingsRequested(page, origin)
                }
            }

            // Page dots (16 x 6 for the page shown, 6 x 6 at 35 percent).
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 4 * card.foldedRow
                spacing: Theme.u(6)
                visible: card.pageCount > 1
                opacity: 1 - card.expand * 2
                Repeater {
                    model: card.pageCount
                    Rectangle {
                        required property int index
                        width: Theme.u(index === card.page ? 16 : 6)
                        height: Theme.u(6)
                        radius: Theme.u(3)
                        color: index === card.page ? Theme.textPrimary : Theme.textFaint
                        Behavior on width { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
                    }
                }
            }

            // Sideways between pages while folded.
            DragHandler {
                id: pager
                target: null
                yAxis.enabled: false
                enabled: card.expand === 0 && card.pageCount > 1
                onTranslationChanged: if (active) card.pageDrag = translation.x
                onActiveChanged: {
                    if (active) return
                    const d = card.pageDrag
                    if (d < -card.pageWidth * 0.2 && card.page < card.pageCount - 1) {
                        card.pageDrag = d + card.pageWidth
                        card.page++
                    } else if (d > card.pageWidth * 0.2 && card.page > 0) {
                        card.pageDrag = d - card.pageWidth
                        card.page--
                    }
                    card.pageDrag = 0
                }
            }
        }

        HorizontalSlider {
            width: parent.width
            value: System.brightness
            glyph: Glyphs.sun
            enabled: System.hasBrightness
            onMoved: (v) => System.brightness = v
        }
        HorizontalSlider {
            width: parent.width
            value: System.muted ? 0 : System.volume
            glyph: Glyphs.speaker
            enabled: System.hasVolume
            onMoved: (v) => System.volume = v
        }

        // What is playing, in a card of its own; nothing when nothing is.
        Rectangle {
            visible: Media.available && (Media.playing || Style.pinMedia)
            width: parent.width
            height: Theme.u(48 + 20)
            radius: Theme.u(14)
            color: Theme.panelTile
            ArtBlob {
                id: art
                x: Theme.u(12)
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(48)
                height: width
                radius: Theme.u(8)
                source: Media.artUrl
            }
            Column {
                anchors.left: art.right
                anchors.leftMargin: Theme.u(10)
                anchors.right: controls.left
                anchors.rightMargin: Theme.u(10)
                anchors.verticalCenter: art.verticalCenter
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: Media.title !== "" ? Media.title : Media.player
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                    font.weight: Theme.weight(Font.DemiBold)
                    lineHeight: Theme.u(15 * 1.25)
                    lineHeightMode: Text.FixedHeight
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: Media.artist !== "" ? Media.artist : Media.playing ? "Playing" : "Paused"
                    color: Theme.textPrimary
                    opacity: 0.75
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(13)
                    lineHeight: Theme.u(13 * 1.25)
                    lineHeightMode: Text.FixedHeight
                }
            }
            Row {
                id: controls
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(12)
                anchors.verticalCenter: art.verticalCenter
                spacing: 0
                MediaButton {
                    anchors.verticalCenter: parent.verticalCenter
                    path: "M19 4 9 12l10 8zM5.8 5h1a.8.8 0 0 1 .8.8v12.4a.8.8 0 0 1 -.8 .8h-1a.8.8 0 0 1 -.8 -.8v-12.4a.8.8 0 0 1 .8 -.8z"
                    onClicked: Media.previous()
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(44)
                    height: width
                    radius: Theme.cornerFor(width)
                    color: Theme.textPrimary
                    scale: playTap.pressed ? 0.92 : 1
                    Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
                    Glyph {
                        anchors.centerIn: parent
                        size: Theme.u(14)
                        filled: true
                        color: Theme.onPrimary
                        path: Media.playing
                              ? "M6.5 4h2a1.5 1.5 0 0 1 1.5 1.5v13a1.5 1.5 0 0 1 -1.5 1.5h-2a1.5 1.5 0 0 1 -1.5 -1.5v-13a1.5 1.5 0 0 1 1.5 -1.5zM15.5 4h2a1.5 1.5 0 0 1 1.5 1.5v13a1.5 1.5 0 0 1 -1.5 1.5h-2a1.5 1.5 0 0 1 -1.5 -1.5v-13a1.5 1.5 0 0 1 1.5 -1.5z"
                              : "M7 4l13 8-13 8z"
                    }
                    TapHandler {
                        id: playTap
                        onTapped: Media.playPause()
                    }
                }
                MediaButton {
                    anchors.verticalCenter: parent.verticalCenter
                    path: "M5 4l10 8-10 8zM17.2 5h1a.8.8 0 0 1 .8.8v12.4a.8.8 0 0 1 -.8 .8h-1a.8.8 0 0 1 -.8 -.8v-12.4a.8.8 0 0 1 .8 -.8z"
                    onClicked: Media.next()
                }
            }
        }
    }

    // A 40pt button with a filled 18pt glyph, no ground.
    component MediaButton: Item {
        id: mb
        property string path
        signal clicked()
        width: Theme.u(40)
        height: width
        opacity: enabled ? 1 : 0.4
        scale: mbTap.pressed ? 0.9 : 1
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        Glyph {
            anchors.centerIn: parent
            size: Theme.u(18)
            filled: true
            path: mb.path
        }
        TapHandler {
            id: mbTap
            onTapped: mb.clicked()
        }
    }
}
