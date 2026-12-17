import QtQuick
import Wild.Ui
import WildSettings.Backend

// One row of the Settings tree, as the "Settings: every menu" board draws
// it: a slab of its own (Theme.card, 4 corners, 16 on the group's outer
// edge), a label (17pt), the current value of a page under its label, and
// on the right a fixed value, a switch or a radio ring; a slider or a
// meter under its label; a button in the accent's light tone (red when it
// destroys something). The group puts 3 points between slabs.
Item {
    id: r
    property var row: []
    property string pageKey
    property bool first: false
    property bool last: false
    signal open(string target)
    signal pressed(string label)

    readonly property string kind: row[0] || ""
    readonly property string label: TreeStore.labelOf(row)
    // Why this phone cannot act on the row yet; empty when it can.
    readonly property string why: TreeStore.whyUnavailable(row)
    readonly property bool tappable: why === "" && (kind === "nav" || kind === "link" || kind === "tog" || kind === "rad" || kind === "btn")
    opacity: why === "" ? 1 : 0.45
    // What a page row shows of the page behind it, under its label.
    readonly property string pageValue: kind === "nav" ? TreeStore.summary(row[3])
        : kind === "link" ? TreeStore.linkValue(row) : ""

    width: parent ? parent.width : 0
    height: kind === "sld" ? sliderCol.height + Theme.u(24)
          : kind === "meter" ? meterCol.height + Theme.u(32)
          : Math.max(Theme.u(56), labelCol.implicitHeight + Theme.u(16))

    // The slab, reaching out over the 18 points of side padding; lighter
    // under the finger (T1).
    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: -Theme.u(18)
        anchors.rightMargin: -Theme.u(18)
        color: tap.pressed && r.tappable ? Qt.tint(Theme.card, Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.04)) : Theme.card
        topLeftRadius: Theme.u(r.first ? 16 : 4)
        topRightRadius: Theme.u(r.first ? 16 : 4)
        bottomLeftRadius: Theme.u(r.last ? 16 : 4)
        bottomRightRadius: Theme.u(r.last ? 16 : 4)
    }

    Column {
        id: labelCol
        visible: r.kind !== "sld" && r.kind !== "meter"
        anchors.left: parent.left
        anchors.right: trailing.left
        anchors.rightMargin: trailing.width > 0 ? Theme.u(12) : 0
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Text {
            id: text
            width: parent.width
            text: r.label
            wrapMode: Text.WordWrap
            color: r.kind === "btn" ? (r.row[2] ? Theme.textDestructive : Theme.accentText) : Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(17)
            font.weight: r.kind === "btn" ? Font.Medium : Font.Normal
        }
        Text {
            visible: r.pageValue !== "" || r.why !== ""
            width: parent.width
            wrapMode: r.why !== "" ? Text.WordWrap : Text.NoWrap
            text: r.why !== "" ? r.why : r.pageValue
            elide: Text.ElideRight
            color: Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g, Theme.textSecondary.b, 0.62)
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(14)
        }
    }

    TextMetrics {
        id: labelLine
        font: text.font
        text: r.label
    }

    Row {
        id: trailing
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(8)
        visible: r.kind !== "sld" && r.kind !== "meter" && r.kind !== "btn"

        Text {
            readonly property string value: r.kind === "val" ? (TreeStore.valueOf(r.pageKey, r.row) || "") : ""
            visible: value !== ""
            anchors.verticalCenter: parent.verticalCenter
            // The label keeps its one line where it can: the value elides
            // first, down to 56 units (chevron and gap: 40).
            width: Math.min(implicitWidth, Math.max(Theme.u(56), r.width - Math.ceil(labelLine.advanceWidth) - 1 - Theme.u(40)))
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignRight
            text: value
            color: Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g, Theme.textSecondary.b, 0.6)
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(15)
            font.features: { "tnum": 1 }
        }
        // The board's switch: 52 by 32, the accent gradient when on, the knob
        // springing across.
        Switch {
            visible: r.kind === "tog"
            anchors.verticalCenter: parent.verticalCenter
            // A row the phone cannot act on shows off, whatever was saved,
            // unless off would be untrue (the dark look).
            checked: r.kind !== "tog" ? false
                   : r.why === "" ? TreeStore.switchOn(r.row[2], r.row[3]) : TreeStore.fixedOn[r.row[2]] === true
            onToggled: TreeStore.setSwitch(r.row[2], checked)
        }
        // The board's radio: a 22pt ring, 7pt thick and peach when chosen.
        Rectangle {
            readonly property bool on: {
                if (r.kind !== "rad") return false
                // Where the phone has only one way (a PIN, gestures), that
                // choice stays shown while the rest are greyed.
                if (r.why !== "" && ["screenlock", "navmode"].indexOf(r.row[1]) < 0) return false
                const c = TreeStore.choice(r.row[1])
                return c === undefined || c === null || c === "" ? !!r.row[3] : c === r.row[2]
            }
            visible: r.kind === "rad"
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(22)
            height: width
            radius: width / 2
            color: "transparent"
            border.width: on ? Theme.u(7) : Theme.u(2)
            border.color: on ? Theme.accent : Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.4)
            Behavior on border.width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }
    }

    Column {
        id: sliderCol
        enabled: r.why === ""
        visible: r.kind === "sld"
        width: parent.width
        y: Theme.u(12)
        spacing: Theme.u(10)
        readonly property int level: r.kind === "sld" ? TreeStore.slider(r.row[2], r.row[3]) : 0
        Item {
            width: parent.width
            height: sLabel.implicitHeight
            Text {
                id: sLabel
                text: r.label
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(15)
            }
            Text {
                anchors.right: parent.right
                text: sliderCol.level + "%"
                color: Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g, Theme.textSecondary.b, 0.6)
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(15)
                font.features: { "tnum": 1 }
            }
        }
        Slider {
            width: parent.width
            from: 0
            to: 100
            value: sliderCol.level
            onMoved: (v) => TreeStore.setSlider(r.row[2], Math.round(v))
        }
    }

    Column {
        id: meterCol
        readonly property int percent: r.kind === "meter" ? TreeStore.meterPercent(r.pageKey) : 0
        visible: r.kind === "meter"
        width: parent.width
        y: Theme.u(16)
        spacing: Theme.u(12)
        Row {
            spacing: Theme.u(10)
            Text {
                text: meterCol.percent + "%"
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(34)
                font.weight: Theme.weight(Font.DemiBold)
                font.features: { "tnum": 1 }
            }
            Text {
                anchors.baseline: parent.children[0].baseline
                text: r.kind === "meter" ? (TreeStore.valueOf(r.pageKey, r.row) || "") : ""
                color: Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g, Theme.textSecondary.b, 0.6)
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(15)
            }
        }
        Rectangle {
            width: parent.width
            height: Theme.u(10)
            radius: Theme.u(5)
            color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.1)
            AccentFill {
                width: parent.width * Math.max(0, Math.min(100, meterCol.percent)) / 100
                height: parent.height
                radius: Theme.u(5)
            }
        }
    }

    TapHandler {
        id: tap
        enabled: r.tappable
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: {
            if (r.kind === "nav") r.open(r.row[3])
            else if (r.kind === "link") r.open(r.row[3])
            else if (r.kind === "tog") TreeStore.setSwitch(r.row[2], !TreeStore.switchOn(r.row[2], r.row[3]))
            else if (r.kind === "rad") TreeStore.choose(r.row[1], r.row[2])
            else if (r.kind === "btn") r.pressed(r.row[1])
        }
    }
}
