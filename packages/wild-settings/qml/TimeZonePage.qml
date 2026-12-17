import QtQuick
import Wild.Ui
import WildSettings.Backend

// Every time zone timedatectl knows, with search; picking one sets it.
Page {
    id: page
    title: qsTr("Time zone")
    property string current: (Sys.run("timedatectl", ["show", "-p", "Timezone", "--value"]).out || "").trim()
    signal picked(string zone)

    property var zones: []
    Component.onCompleted: Sys.start("timedatectl", ["list-timezones"], r => page.zones = r.out.split("\n").filter(z => z.length > 0))

    readonly property var shown: {
        const q = search.text.trim().toLowerCase().replace(/ /g, "_")
        return q.length === 0 ? zones : zones.filter(z => z.toLowerCase().indexOf(q) >= 0)
    }

    Gap { size: 16 }

    SearchField {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: qsTr("Find a city or region")
    }

    Gap { size: 14 }

    Group {
        Repeater {
            model: page.shown.slice(0, 80)
            delegate: CheckRow {
                required property string modelData
                iconStyle: "none"
                minHeight: 52
                title: modelData.split("/").slice(-1)[0].replace(/_/g, " ")
                subtitle: modelData.split("/").slice(0, -1).join(", ").replace(/_/g, " ")
                selected: modelData === page.current
                onClicked: {
                    Sys.start("timedatectl", ["set-timezone", modelData], () => {})
                    page.picked(modelData)
                    page.back()
                }
            }
        }
    }

    Note {
        visible: page.shown.length > 80
        text: qsTr("Type to find more.")
    }
}
