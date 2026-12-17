import QtQuick
import QtQuick.Shapes
import Wild.Ui
import WildSettings.Backend

// Customise the lock screen (StyleLock.dc.html): clock face and colour,
// what notifications show while locked, and the two shortcuts. Nothing is
// saved until Done.
Page {
    id: page
    headerStyle: "none"
    background: Theme.bgApp

    property int face: Style.lockClockStyle
    property string colour: Style.lockClockColour
    property string notes: Style.lockNotifications
    property bool torch: Style.lockShortcutTorch
    property bool camera: Style.lockShortcutCamera

    readonly property var colours: ["#ffffff", "#ffd0b8", "#ffab8f", "#c58ee0", "#8fb4ff", "#b6f0c8"]
    readonly property var help: ({
        "count": qsTr("Only how many. Nothing about who or which app until you unlock."),
        "hide-details": qsTr("Shows which app, never the sender or the message."),
        "show-all": qsTr("Shows senders and messages to anyone holding your phone."),
        "hide-silent": qsTr("Shows senders and messages, leaving out silent notifications."),
        "none": qsTr("Nothing about notifications until you unlock.")
    })

    backdrop: Wallpaper {
        y: Theme.topInset - Theme.u(Theme.statusBar)
        width: page.width
        height: page.height - y
        wallpaper: Style.wallpaper
        dimTop: 0.25
        dimBottom: 0.25
    }

    CustomiseBar {
        width: parent.width
        onCancel: page.back()
        onDone: {
            Style.apply({ "lock/clockStyle": page.face, "lock/clockColour": page.colour,
                          "lock/notifications": page.notes, "lock/shortcutTorch": page.torch,
                          "lock/shortcutCamera": page.camera })
            page.back()
        }
    }

    Gap { size: 14 }

    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(300)
        height: clockColumn.height + Theme.u(16)
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Qt.rgba(1, 1, 1, 0.45)
                strokeWidth: Theme.u(2)
                strokeStyle: ShapePath.DashLine
                dashPattern: [3, 2]
                fillColor: "transparent"
                PathRectangle {
                    x: Theme.u(1); y: Theme.u(1)
                    width: page.width > 0 ? Theme.u(298) : 0
                    height: clockColumn.height + Theme.u(14)
                    radius: Theme.u(13)
                }
            }
        }
        Column {
            id: clockColumn
            y: Theme.u(6)
            width: parent.width
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatDate(new Date(), "dddd d MMMM")
                color: "#ffffff"
                font.family: Theme.fontClock
                font.pixelSize: Theme.u(16)
                font.weight: Theme.weight(500)
            }
            ClockText {
                anchors.horizontalCenter: parent.horizontalCenter
                face: page.face
                size: 104
                color: page.colour
                height: Theme.u(106)
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Gap { size: 16 }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: Theme.u(62)
        radius: Theme.u(22)
        color: Theme.card
        Rectangle {
            id: noteIcon
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(36)
            height: width
            radius: width / 2
            color: page.notes === "count" ? "#25272b" : "#4d7fe7"
            Icon {
                anchors.centerIn: parent
                visible: page.notes === "count"
                name: "bell"
                size: 18
                }
        }
        Column {
            anchors.left: noteIcon.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(1)
            Item {
                visible: page.notes !== "count"
                width: parent.width
                height: from.height
                Label { id: from; text: page.notes === "show-all" ? "Sam" : qsTr("Messages"); size: 13; opacity: 0.8 }
                Label { anchors.right: parent.right; text: qsTr("now"); size: 13; opacity: 0.8 }
            }
            Label {
                width: parent.width
                text: page.notes === "count" ? qsTr("4 notifications")
                    : page.notes === "hide-details" ? qsTr("Contents hidden") : qsTr("Running ten minutes late, save me a seat")
                size: 15
                weight: page.notes === "show-all" ? 400 : 600
                elide: Text.ElideRight
            }
            Label {
                visible: page.notes === "count"
                text: qsTr("Unlock to view")
                size: 13
                opacity: 0.8
            }
        }
    }

    overlay: Sheet {
        y: Theme.topInset + Theme.u(404 - Theme.statusBar)
        width: page.width
        height: page.height - y
        dismissable: false
        spacing: 14

        Column {
            width: parent.width
            spacing: Theme.u(10)
            SectionHeader { caps: true; text: qsTr("Clock") }
            Grid {
                id: faces
                width: parent.width
                columns: 4
                spacing: Theme.u(8)
                readonly property real cell: (width - 3 * spacing) / 4
                Repeater {
                    model: [qsTr("Thin"), qsTr("Bold"), qsTr("Serif"), qsTr("Rounded")]
                    delegate: ChoiceTile {
                        required property string modelData
                        required property int index
                        width: faces.cell
                        tileHeight: 60
                        radius: Theme.u(Theme.radiusControl)
                        selected: page.face === index
                        Accessible.name: modelData
                        onClicked: page.face = index
                        ClockText { face: index; size: 28; text: "09" }
                    }
                }
            }
            Row {
                width: parent.width
                spacing: (width - 6 * Theme.u(46)) / 5
                Repeater {
                    model: page.colours
                    delegate: Swatch {
                        required property string modelData
                        required property int index
                        ringSize: 46
                        dotSize: 34
                        color: modelData
                        label: qsTr("Clock colour %1").arg(index + 1)
                        selected: Qt.colorEqual(page.colour, modelData)
                        onClicked: page.colour = modelData
                    }
                }
            }
        }

        Column {
            width: parent.width
            spacing: Theme.u(8)
            SectionHeader { caps: true; text: qsTr("Notifications when locked") }
            SegmentedControl {
                width: parent.width
                options: [["count", qsTr("Count")], ["hide-details", qsTr("Hide details")], ["show-all", qsTr("Show all")]]
                current: page.notes
                onPicked: (v) => page.notes = v
            }
            Label {
                width: parent.width
                height: Math.max(implicitHeight, Theme.u(36))
                text: page.help[page.notes] || ""
                size: 13
                lineHeightMode: Text.FixedHeight
                lineHeight: Theme.fs(18)
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
        }

        Column {
            width: parent.width
            spacing: Theme.u(8)
            SectionHeader { caps: true; text: qsTr("Shortcuts on the lock screen") }
            Row {
                width: parent.width
                spacing: Theme.u(8)
                ToggleTile {
                    width: (parent.width - parent.spacing) / 2
                    icon: "torch"
                    text: qsTr("Torch")
                    checked: page.torch
                    onToggled: (c) => page.torch = c
                }
                ToggleTile {
                    width: (parent.width - parent.spacing) / 2
                    icon: "camera"
                    text: qsTr("Camera")
                    checked: page.camera
                    onToggled: (c) => page.camera = c
                }
            }
        }
    }
}
