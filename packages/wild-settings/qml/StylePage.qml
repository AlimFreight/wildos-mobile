import QtQuick
import Wild.Ui
import WildSettings.Backend

// Wallpaper and style (Style.dc.html). Every choice is written to
// style.conf straight away; the shell follows within a second.
Page {
    id: page
    title: qsTr("Wallpaper and style")
    headerTopPadding: 10

    readonly property string wall: Style.wallpaper
    // A built-in wallpaper's swatches are the design's; a photo's are taken
    // from it on the phone.
    readonly property var palette: {
        if (Wallpapers.isBuiltIn(wall)) return Wallpapers.palette(wall)
        const p = Style.paletteFor(wall)
        return p.length > 0 ? p : [Theme.glacier]
    }
    readonly property int swatch: {
        for (let i = 0; i < palette.length; ++i) {
            if (Qt.colorEqual(palette[i], Style.accent)) return i
        }
        return -1
    }
    readonly property color accent: Style.accent
    readonly property bool light: Style.appearance === "light"

    function go(file) { pageStack.push(Qt.resolvedUrl(file)) }

    component PreviewCard: Rectangle {
        id: card
        property string label
        default property alias inner: holder.data
        signal clicked()
        width: Theme.u(132)
        height: Theme.u(280)
        radius: Theme.u(Theme.radiusCard)
        color: Theme.bgWallUnder
        Wallpaper {
            anchors.fill: parent
            anchors.margins: 1
            radius: card.radius
            wallpaper: page.wall
            dimTop: 0.25
            dimBottom: 0.25
        }
        Item { id: holder; anchors.fill: parent }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(10)
            text: card.label
            size: 11
            weight: 600
        }
        Pressable { anchors.fill: parent; radius: card.radius; onClicked: card.clicked() }
    }

    component MiniCard: Rectangle {
        radius: Theme.u(10)
        color: page.light ? Qt.rgba(250 / 255, 250 / 255, 252 / 255, 0.92) : Theme.surface1
        border.color: page.light ? "transparent" : Theme.border
        border.width: page.light ? 0 : 1
        clip: true
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Theme.u(3)
            color: page.accent
        }
    }

    Gap { size: 16 }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.u(14)

        PreviewCard {
            label: qsTr("Lock screen")
            onClicked: page.go("StyleLockPage.qml")
            Column {
                y: Theme.u(30)
                width: parent.width
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Qt.formatDate(new Date(), "dddd d MMMM")
                    color: Style.lockClockColour
                    font.family: Theme.fontClock
                    font.pixelSize: Theme.u(11)
                    font.weight: Theme.weight(500)
                }
                ClockText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    face: Style.lockClockStyle
                    size: 40
                    color: Style.lockClockColour
                }
            }
            Rectangle {
                x: Theme.u(10)
                y: Theme.u(196)
                width: parent.width - 2 * x
                height: Theme.u(30)
                radius: Theme.u(10)
                color: page.light ? Qt.rgba(250 / 255, 250 / 255, 252 / 255, 0.92) : Theme.surface1
                border.color: page.light ? "transparent" : Theme.border
                border.width: page.light ? 0 : 1
                Row {
                    x: Theme.u(8)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(6)
                    Rectangle { width: Theme.u(12); height: width; radius: width / 2; color: "#2a2c31" }
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Style.lockNotifications === "count" ? qsTr("4 notifications")
                            : Style.lockNotifications === "hide-details" ? qsTr("Contents hidden") : qsTr("Sam: running late")
                        size: 11
                        weight: 600
                        color: page.light ? Theme.textOnLight : Theme.textPrimary
                    }
                }
            }
        }

        PreviewCard {
            label: qsTr("Home screen")
            onClicked: page.go("StyleHomePage.qml")
            Grid {
                x: Theme.u(10)
                y: Theme.u(30)
                width: parent.width - 2 * x
                columns: 2
                spacing: Theme.u(5)
                MiniCard { width: (parent.width - parent.spacing) / 2; height: Theme.u(44) }
                MiniCard { width: (parent.width - parent.spacing) / 2; height: Theme.u(44) }
            }
            MiniCard {
                x: Theme.u(10)
                y: Theme.u(30 + 44 + 5)
                width: parent.width - 2 * x
                height: Theme.u(22)
            }
            Grid {
                x: Theme.u(6)
                y: Theme.u(130)
                width: parent.width - 2 * x
                columns: 4
                rowSpacing: Theme.u(10)
                Repeater {
                    model: Pebbles.order
                    delegate: Item {
                        required property string modelData
                        width: (Theme.u(132) - 2 * Theme.u(6)) / 4
                        height: Theme.u(24)
                        AppIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: Theme.u(24)
                            key: parent.modelData
                            look: Style.homeLook
                            shape: Style.homeShape
                            tint: Theme.accent
                        }
                    }
                }
            }
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(16); caps: true; text: qsTr("Wallpaper") }
    Gap { size: 10 }

    Grid {
        id: walls
        x: Theme.u(16)
        width: parent.width - 2 * x
        columns: 5
        columnSpacing: Theme.u(8)
        rowSpacing: Theme.u(8)
        readonly property real cell: (width - 4 * columnSpacing) / 5
        readonly property bool photoChosen: !Wallpapers.isBuiltIn(page.wall)

        Repeater {
            model: Wallpapers.ids
            delegate: Rectangle {
                required property string modelData
                width: walls.cell
                height: Theme.u(48)
                radius: Theme.u(14)
                color: "transparent"
                border.width: Theme.u(2)
                border.color: page.wall === modelData ? "#ffffff" : "transparent"
                Accessible.role: Accessible.RadioButton
                Accessible.name: Wallpapers.names[modelData]
                Wallpaper {
                    anchors.fill: parent
                    anchors.margins: Theme.u(4)
                    radius: Theme.u(10)
                    wallpaper: parent.modelData
                    dimTop: 0
                    dimBottom: 0
                    layer.enabled: true
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: Style.apply({ wallpaper: parent.modelData, accent: Wallpapers.palette(parent.modelData)[0] })
                }
            }
        }
        Rectangle {
            width: walls.cell
            height: Theme.u(48)
            radius: Theme.u(14)
            color: Theme.surface1
            border.width: walls.photoChosen ? Theme.u(2) : 1
            border.color: walls.photoChosen ? "#ffffff" : Theme.skeleton
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Choose from your photos")
            Wallpaper {
                visible: walls.photoChosen
                anchors.fill: parent
                anchors.margins: Theme.u(4)
                radius: Theme.u(10)
                wallpaper: walls.photoChosen ? page.wall : "ember"
                dimTop: 0
                dimBottom: 0
                layer.enabled: true
            }
            Icon {
                visible: !walls.photoChosen
                anchors.centerIn: parent
                name: "plus"
                size: 20
                }
            Pressable {
                anchors.fill: parent
                radius: parent.radius
                onClicked: page.go("PhotoWallpaperPage.qml")
            }
        }
    }

    Gap { size: 18 }
    SectionHeader { x: Theme.u(16); caps: true; text: qsTr("Colours from your wallpaper") }
    Gap { size: 10 }

    Row {
        x: Theme.u(16)
        spacing: Theme.u(10)
        Repeater {
            model: page.palette
            delegate: Swatch {
                required property string modelData
                required property int index
                color: modelData
                selected: page.swatch === index
                label: qsTr("Colour %1").arg(index + 1)
                onClicked: Style.accent = modelData
            }
        }
    }

    Gap { size: 18 }
    SectionHeader { x: Theme.u(16); caps: true; text: qsTr("Appearance") }
    Gap { size: 10 }

    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        options: [["dark", qsTr("Dark")], ["light", qsTr("Light")], ["auto", qsTr("Auto")]]
        // style.conf appearance: Wild.Ui and the shell follow it as it
        // changes.
        current: ["dark", "light", "auto"].indexOf(Style.appearance) >= 0 ? Style.appearance : "dark"
        onPicked: (v) => Style.setAppearance(v)
    }

    Gap { size: 18 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Home screen and icons")
            subtitle: qsTr("Look, shape and size")
            minHeight: 60
            onClicked: page.go("StyleHomePage.qml")
        }
        ListRow {
            title: qsTr("Lock screen")
            subtitle: qsTr("Clock, notifications and shortcuts")
            minHeight: 60
            onClicked: page.go("StyleLockPage.qml")
        }
        ListRow {
            title: qsTr("About wallpapers")
            subtitle: qsTr("Who made them")
            minHeight: 60
            onClicked: page.go("AboutWallpapersPage.qml")
        }
    }
}
