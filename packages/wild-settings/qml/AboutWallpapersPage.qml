import QtQuick
import Wild.Ui

// Who made the built-in wallpapers, for those that are someone else's work.
Page {
    id: page
    title: qsTr("About wallpapers")

    Gap { size: 16 }

    Group {
        Repeater {
            model: [["lagoon", "Lagoon"], ["iris", "Iris"], ["meadow", "Meadow"]]
            delegate: ListRow {
                required property var modelData
                iconStyle: "none"
                titleWeight: 400
                chevron: false
                title: Wallpapers.names[modelData[0]]
                subtitle: qsTr("By Andrei Castanha, on Unsplash")
            }
        }
    }

    Note {
        text: qsTr("Used under the Unsplash licence, which lets anyone use these pictures for free.")
    }
}
