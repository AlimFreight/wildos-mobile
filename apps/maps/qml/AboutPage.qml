import QtQuick
import Wild.Ui

// Where the map comes from and what Maps sends over the network, said
// plainly: the credits the licences require, and the one server it uses.
Page {
    id: page
    title: qsTr("About Maps")

    Gap { size: 8 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            width: parent.width
            title: qsTr("Map data")
            subtitle: qsTr("© OpenStreetMap contributors, ODbL. %1").arg(Maps.dataVersion)
            iconStyle: "plain"
            icon: "globe"
            chevron: false
            onClicked: Maps.openExternally("https://www.openstreetmap.org/copyright")
        }
        ListRow {
            width: parent.width
            title: qsTr("Map engine")
            subtitle: qsTr("CoMaps, Apache License 2.0, by the CoMaps contributors")
            iconStyle: "plain"
            icon: "info"
            chevron: false
            onClicked: Maps.openExternally("https://www.comaps.app")
        }
        ListRow {
            width: parent.width
            title: qsTr("Voice")
            subtitle: Maps.voiceAvailable ? qsTr("eSpeak NG, GPL 3.0, on this phone") : qsTr("Not available")
            iconStyle: "plain"
            icon: "speaker"
            chevron: false
            interactive: false
        }
    }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Privacy")
        topPadding: Theme.u(24)
        bottomPadding: Theme.u(10)
    }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        anchors.rightMargin: Theme.u(Theme.sectionInset)
        wrapMode: Text.WordWrap
        size: 15
        color: Theme.textCardBody
        text: qsTr("Maps only goes online to download the maps you choose and to check them for updates, from %1. Searches, directions, your location and saved places never leave this phone. There are no accounts, no ads and no tracking.").arg(Maps.mapServer)
    }
}
