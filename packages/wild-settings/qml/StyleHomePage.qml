import QtQuick
import Wild.Ui
import WildSettings.Backend

// Customise the home screen (StyleHome.dc.html): icon look (Tinted takes
// the accent, per the build brief), shape and size, previewed live on the wallpaper. Nothing is saved until Done.
Page {
    id: page
    headerStyle: "none"
    background: Theme.bgApp

    property string look: Style.homeLook
    property string shape: Style.homeShape
    property string size: Style.homeSize
    readonly property bool dense: size === "dense"

    backdrop: Wallpaper {
        y: Theme.topInset - Theme.u(Theme.statusBar)
        width: page.width
        height: page.height - y
        wallpaper: Style.wallpaper
        dimTop: 0.30
        dimBottom: 0.45
    }

    CustomiseBar {
        width: parent.width
        title: qsTr("Customise")
        onCancel: page.back()
        onDone: {
            Style.apply({ "home/look": page.look, "home/shape": page.shape, "home/size": page.size })
            page.back()
        }
    }

    Grid {
        id: grid
        x: Theme.u(8)
        width: parent.width - 2 * x
        topPadding: Theme.u(24)
        columns: page.dense ? 5 : 4
        rowSpacing: Theme.u(8)
        Repeater {
            model: Pebbles.order
            delegate: Column {
                required property string modelData
                width: grid.width / grid.columns
                topPadding: Theme.u(6)
                bottomPadding: Theme.u(6)
                spacing: Theme.u(8)
                AppIcon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: Theme.u(page.dense ? 50 : 60)
                    key: parent.modelData
                    look: page.look
                    shape: page.shape
                    tint: Theme.accent
                }
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Pebbles.names[parent.modelData]
                    size: page.dense ? 11 : 13
                    weight: 500
                }
            }
        }
    }

    // At 396 as the board has it, unless that leaves the Apps switch on
    // the home indicator: then the sheet starts higher, so it all fits
    // with 28 points clear underneath.
    overlay: Sheet {
        y: Math.min(Theme.topInset + Theme.u(396 - Theme.statusBar),
                    page.height - Theme.bottomInset - options.height - Theme.u(10 + 5 + 16 + 28))
        width: page.width
        height: page.height - y
        dismissable: false

        Column {
            id: options
            width: parent.width
            spacing: Theme.u(10)
            SectionHeader { caps: true; text: qsTr("Look") }
            Grid {
                id: looks
                width: parent.width
                columns: 3
                spacing: Theme.u(8)
                readonly property real cell: (width - 2 * spacing) / 3
                Repeater {
                    model: [["colour", qsTr("Colour")], ["dark", qsTr("Dark")], ["tinted", qsTr("Tinted")]]
                    delegate: ChoiceTile {
                        required property var modelData
                        width: looks.cell
                        label: modelData[1]
                        selected: page.look === modelData[0]
                        onClicked: page.look = modelData[0]
                        AppIcon {
                            size: Theme.u(34)
                            key: "messages"
                            look: modelData[0]
                            shape: page.shape
                            tint: Theme.accent
                        }
                    }
                }
            }

            Gap { size: 6 }
            SectionHeader { caps: true; text: qsTr("Shape") }
            Grid {
                id: shapes
                width: parent.width
                columns: 4
                spacing: Theme.u(8)
                readonly property real cell: (width - 3 * spacing) / 4
                Repeater {
                    model: [["natural", qsTr("Natural")], ["circle", qsTr("Circle")], ["squircle", qsTr("Squircle")], ["rounded", qsTr("Rounded")]]
                    delegate: ChoiceTile {
                        required property var modelData
                        width: shapes.cell
                        tileHeight: 68
                        labelSize: 12
                        label: modelData[1]
                        selected: page.shape === modelData[0]
                        onClicked: page.shape = modelData[0]
                        PebbleIcon {
                            width: Theme.u(30)
                            height: width
                            app: "messages"
                            shape: modelData[0]
                            bubbleOnly: true
                            colourOverride: { const f = page.shape === modelData[0] ? "#ffffff" : "#8a8d96"; return { bg: f, fg: f, ac: f } }
                        }
                    }
                }
            }

            Gap { size: 6 }
            SectionHeader { caps: true; text: qsTr("Size") }
            SegmentedControl {
                width: parent.width
                options: [["standard", qsTr("4 × 4")], ["dense", qsTr("5 × 5")]]
                current: page.size
                onPicked: (v) => page.size = v
            }

            Gap { size: 6 }
            SectionHeader { caps: true; text: qsTr("Apps") }
            // style.conf home/addNewApps, which the shell reads when an app
            // is installed. It applies at once, like the pull-down's switches.
            Item {
                objectName: "style-add-new-apps"
                width: parent.width
                height: Theme.u(52)
                Label {
                    anchors.left: parent.left
                    anchors.right: addSwitch.left
                    anchors.rightMargin: Theme.u(12)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Add new apps to Home")
                    size: 16
                    weight: 500
                }
                Switch {
                    id: addSwitch
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: styleConf.revision >= 0 && styleConf.boolValue("home/addNewApps", true)
                    onToggled: (on) => styleConf.setValue("home/addNewApps", on)
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.rightMargin: addSwitch.width + Theme.u(12)
                    onClicked: addSwitch.toggled(!addSwitch.checked)
                }
                IniFile { id: styleConf; name: "style" }
            }
        }
    }
}
