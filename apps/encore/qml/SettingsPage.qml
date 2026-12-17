import QtQuick
import Wild.Ui
import WildEncore
import "Fmt.js" as Fmt

// Encore's settings, in the Settings app's grouped rows.
Page {
    id: page
    property var app
    title: qsTr("Settings")
    bottomPadding: 24 + app.playerReserve / Theme.u(1)

    SectionHeader { x: Theme.u(22); text: qsTr("Sound quality") }
    Gap { size: 8 }
    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        options: [["low", qsTr("Data saver")], ["high", qsTr("High")]]
        current: page.app.settings.quality
        onPicked: (v) => page.app.setting("quality", v)
    }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("Data saver streams about 70 kbps, around 30 MB an hour. High is up to 160 kbps. Songs kept on the phone use the same quality.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    Gap { size: 16 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Keep playing similar songs")
            subtitle: qsTr("When the queue ends")
            chevron: false
            interactive: false
            Switch {
                checked: page.app.settings.autoplay
                onToggled: (on) => page.app.setting("autoplay", on)
            }
        }
    }

    Gap { size: 22 }
    SectionHeader { x: Theme.u(22); text: qsTr("Storage") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Songs on this phone")
            value: Fmt.bytes(page.app.offline.reduce((s, t) => s + (t.size || 0), 0))
            chevron: false
            interactive: false
        }
        ListRow {
            property real used: Store.usage("cache")
            title: qsTr("Clear cache")
            value: Fmt.bytes(used)
            chevron: false
            onClicked: { Store.clearCache(); used = Store.usage("cache"); page.app.toast(qsTr("Cache cleared")) }
        }
        ListRow {
            title: qsTr("Clear what you played lately")
            titleColor: Theme.textDestructive
            chevron: false
            onClicked: { page.app.recent = []; Store.save("recent", []); page.app.toast(qsTr("Cleared")) }
        }
    }

    Gap { size: 22 }
    NoteCard {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        text: qsTr("Encore talks to YouTube Music directly, without an account. YouTube sees your connection's address, as it would in a browser. Encore is not made or approved by YouTube or Google.")
    }
}
