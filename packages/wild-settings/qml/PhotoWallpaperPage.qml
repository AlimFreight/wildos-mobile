import QtQuick
import Wild.Ui
import WildSettings.Backend

// Pick one of your own photos (from Pictures) as the wallpaper.
Page {
    id: page
    title: qsTr("Your photos")
    readonly property var photos: Style.pictures()

    Gap { size: 16 }

    Grid {
        id: grid
        x: Theme.u(16)
        width: parent.width - 2 * x
        columns: 3
        spacing: Theme.u(8)
        readonly property real cell: (width - 2 * spacing) / 3
        Repeater {
            model: page.photos
            delegate: Rectangle {
                required property string modelData
                width: grid.cell
                height: grid.cell * 1.6
                radius: Theme.u(14)
                color: "transparent"
                border.width: Theme.u(2)
                border.color: Style.wallpaper === modelData ? "#ffffff" : "transparent"
                Wallpaper {
                    anchors.fill: parent
                    anchors.margins: Theme.u(4)
                    radius: Theme.u(10)
                    wallpaper: parent.modelData
                    dimTop: 0
                    dimBottom: 0
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        const swatches = Style.paletteFor(parent.modelData)
                        Style.apply({ wallpaper: parent.modelData,
                                      accent: swatches.length > 0 ? swatches[0] : "#8fb4ff" })
                        page.back()
                    }
                }
            }
        }
    }

    Label {
        visible: page.photos.length === 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("No photos yet. Pictures you take or save to the Pictures folder show up here.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
