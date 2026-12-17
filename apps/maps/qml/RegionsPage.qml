import QtQuick
import Wild.Ui

// One level of the map catalogue: countries, then their regions, each with
// its download size, so you know what it costs before you tap.
Page {
    id: page
    property string parentId: ""
    property var items: Maps.regions(parentId)

    Connections {
        target: Maps
        function onRegionsChanged() { refresh.restart() }
    }
    Timer {
        id: refresh
        interval: 300
        onTriggered: page.items = Maps.regions(page.parentId)
    }

    Component.onDestruction: Qt.inputMethod.hide()

    // The full list of countries is long; type to narrow it.
    property string filter: ""
    readonly property var shown: filter.length === 0 ? items
        : items.filter(r => r.name.toLowerCase().indexOf(filter.toLowerCase()) >= 0)

    Gap { size: 8 }

    SearchField {
        visible: page.items.length > 12
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("Find a country or region")
        onTextChanged: page.filter = text.trim()
        onAccepted: Qt.inputMethod.hide()
    }

    Gap { size: 12; visible: page.items.length > 12 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        visible: page.shown.length > 0
        Repeater {
            model: page.shown
            delegate: ListRow {
                required property var modelData
                width: parent ? parent.width : 0
                title: modelData.name
                subtitle: {
                    if (modelData.group) {
                        return modelData.localCount > 0
                               ? qsTr("%1 of %2 regions on this phone").arg(modelData.localCount).arg(modelData.count)
                               : qsTr("%1 regions, %2").arg(modelData.count).arg(modelData.sizeText)
                    }
                    switch (modelData.state) {
                    case "ready": return qsTr("On this phone, %1").arg(modelData.localSizeText)
                    case "downloading": return qsTr("Downloading, %1").arg(Math.round(modelData.progress * 100) + "%")
                    case "queued": return qsTr("Waiting to download")
                    case "update": return qsTr("Update available, %1").arg(modelData.sizeText)
                    case "failed": return qsTr("Download failed. Tap to try again")
                    default: return modelData.sizeText
                    }
                }
                iconStyle: "none"
                chevron: modelData.group
                minHeight: 64
                onClicked: {
                    Qt.inputMethod.hide()
                    if (modelData.group) {
                        page.pageStack.push(Qt.resolvedUrl("RegionsPage.qml"), { parentId: modelData.id, title: modelData.name })
                    } else if (modelData.state === "absent" || modelData.state === "failed" || modelData.state === "update") {
                        Maps.download(modelData.id)
                    }
                }
                Item {
                    visible: !modelData.group && modelData.state !== "ready"
                    width: Theme.u(44)
                    height: Theme.u(44)
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.state === "absent" ? qsTr("Download %1").arg(modelData.name) : qsTr("Stop downloading %1").arg(modelData.name)
                    Icon {
                        anchors.centerIn: parent
                        name: modelData.state === "downloading" || modelData.state === "queued" ? "close" : "download"
                        size: 20
                        color: Theme.accent
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: width / 2
                        onClicked: modelData.state === "downloading" || modelData.state === "queued"
                                   ? Maps.cancelDownload(modelData.id) : Maps.download(modelData.id)
                    }
                }
                Icon {
                    visible: !modelData.group && modelData.state === "ready"
                    name: "check"
                    size: 20
                    color: Theme.textSecondary
                }
            }
        }
    }
}
