import QtQuick
import Wild.Ui

// Offline maps, laid out like a Settings page: what is on the phone and how
// big it is, then every country to add. Everything Maps does (drawing,
// search, directions) works from these files with no connection.
Page {
    id: page
    // Opening the list is when newer maps matter.
    Component.onCompleted: Maps.checkForUpdates(3600)
    title: qsTr("Offline maps")

    property var local: Maps.downloadedRegions()
    property var removing: null

    Connections {
        target: Maps
        function onRegionsChanged() { refresh.restart() }
    }
    Timer {
        id: refresh
        interval: 300
        onTriggered: page.local = Maps.downloadedRegions()
    }

    Gap { size: 8 }

    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "info"
        title: qsTr("%1 on this phone").arg(Maps.formatBytes(Maps.downloadedBytes))
        body: qsTr("Maps, search and directions work without a connection wherever a map is downloaded. Maps from OpenStreetMap, %1.").arg(Maps.dataVersion)
    }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("On this phone")
        topPadding: Theme.u(24)
        bottomPadding: Theme.u(10)
    }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: page.local
            delegate: ListRow {
                required property var modelData
                width: parent ? parent.width : 0
                title: modelData.name
                subtitle: modelData.state === "downloading"
                          ? qsTr("Downloading, %1").arg(Math.round(modelData.progress * 100) + "%")
                          : modelData.state === "queued" ? qsTr("Waiting to download")
                          : modelData.state === "update" ? qsTr("Update available, %1").arg(modelData.sizeText)
                          : modelData.state === "failed" ? qsTr("Download failed. Tap to try again")
                          : modelData.localSizeText
                iconStyle: "none"
                chevron: false
                interactive: modelData.state === "failed" || modelData.state === "update"
                onClicked: Maps.download(modelData.id)
                Item {
                    visible: !modelData.world
                    width: Theme.u(44)
                    height: Theme.u(44)
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.state === "downloading" || modelData.state === "queued"
                                     ? qsTr("Stop downloading %1").arg(modelData.name) : qsTr("Delete %1").arg(modelData.name)
                    Icon {
                        anchors.centerIn: parent
                        name: modelData.state === "downloading" || modelData.state === "queued" ? "close" : "trash"
                        size: 20
                        color: Theme.textSecondary
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: width / 2
                        onClicked: modelData.state === "downloading" || modelData.state === "queued"
                                   ? Maps.cancelDownload(modelData.id) : (page.removing = modelData)
                    }
                }
            }
        }
    }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Add a map")
        topPadding: Theme.u(24)
        bottomPadding: Theme.u(10)
    }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            width: parent.width
            title: qsTr("All countries")
            subtitle: qsTr("Choose a country or a region of it")
            iconStyle: "circle"
            icon: "globe"
            onClicked: page.pageStack.push(Qt.resolvedUrl("RegionsPage.qml"), { parentId: "", title: qsTr("All countries") })
        }
    }

    overlay: ConfirmSheet {
        anchors.fill: parent
        open: page.removing !== null
        title: qsTr("Delete %1?").arg(page.removing ? page.removing.name : "")
        body: qsTr("This frees %1. You can download it again at any time.").arg(page.removing ? page.removing.localSizeText : "")
        confirmText: qsTr("Delete")
        destructive: true
        onConfirmed: { Maps.removeRegion(page.removing.id); page.removing = null }
        onCancelled: page.removing = null
    }
}
