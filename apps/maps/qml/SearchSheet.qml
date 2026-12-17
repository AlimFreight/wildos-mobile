import QtQuick
import Wild.Ui
import "MapIcons.js" as MapIcons

// Search, as a card that floats at the bottom like the share sheet and
// slides up to fill the screen while you type. Search runs on the phone
// over the downloaded maps; nothing typed here leaves it.
Item {
    id: sheet
    property bool expanded: false
    readonly property real cardTop: card.y
    signal savedRequested()
    signal offlineMapsRequested()

    function collapse() {
        field.text = ""
        field.input.focus = false
        Qt.inputMethod.hide()
        sheet.forceActiveFocus()
        Maps.cancelSearch()
        expanded = false
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: sheet.expanded ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; enabled: sheet.expanded; onClicked: sheet.collapse() }
    }

    Rectangle {
        id: card
        readonly property real collapsedHeight: content.y + field.height + Theme.u(12) + chips.height + Theme.u(16)
        x: Theme.u(8)
        width: parent.width - 2 * x
        height: sheet.expanded ? parent.height - Theme.topInset - Theme.u(16) : collapsedHeight
        y: parent.height - height - Theme.u(8) + drag.offset
        radius: Theme.u(Theme.radiusCard)
        color: Theme.textOnLight
        border.color: Theme.border
        border.width: 1
        clip: true
        Behavior on height {
            enabled: (!drag.active) && !Theme.reducedMotion
            SpringAnimation { spring: Theme.qtPanel.spring; damping: Theme.qtPanel.damping; epsilon: 0.25 }
        }

        MouseArea { anchors.fill: parent }

        Rectangle {
            y: Theme.u(10)
            anchors.horizontalCenter: parent.horizontalCenter
            width: Theme.u(40)
            height: Theme.u(5)
            radius: Theme.u(3)
            color: Theme.skeleton
        }
        // Drag the top up to open, down to close.
        MouseArea {
            id: drag
            property real startY: 0
            property real offset: 0
            property bool active: false
            width: parent.width
            height: Theme.u(26)
            preventStealing: true
            onPressed: (m) => { startY = mapToItem(sheet, m.x, m.y).y; active = true }
            onPositionChanged: (m) => {
                const d = mapToItem(sheet, m.x, m.y).y - startY
                offset = sheet.expanded ? Math.max(0, d) : Math.min(0, d) * 0.3
            }
            onReleased: (m) => {
                const d = mapToItem(sheet, m.x, m.y).y - startY
                active = false
                offset = 0
                if (sheet.expanded && d > Theme.u(90)) sheet.collapse()
                else if (!sheet.expanded && d < -Theme.u(30)) sheet.expanded = true
            }
            onCanceled: { active = false; offset = 0 }
        }

        Column {
            id: content
            x: Theme.u(12)
            y: Theme.u(24)
            width: parent.width - 2 * x
            spacing: Theme.u(12)

            SearchField {
                id: field
                width: parent.width
                placeholder: qsTr("Search Maps")
                input.onActiveFocusChanged: if (input.activeFocus) sheet.expanded = true
                onTextChanged: typing.restart()
                onAccepted: { typing.stop(); Maps.search(text) }
            }

            Flickable {
                id: chips
                visible: !sheet.expanded || field.text.length === 0
                width: parent.width
                height: Theme.u(40)
                contentWidth: chipRow.width
                flickableDirection: Flickable.HorizontalFlick
                clip: true
                Row {
                    id: chipRow
                    spacing: Theme.u(8)
                    Repeater {
                        model: [
                            { key: "saved", text: qsTr("Saved"), path: MapIcons.star },
                            { key: "q", text: qsTr("Food"), path: MapIcons.food, query: qsTr("restaurant") },
                            { key: "q", text: qsTr("Coffee"), path: MapIcons.coffee, query: qsTr("cafe") },
                            { key: "q", text: qsTr("Fuel"), path: MapIcons.fuel, query: qsTr("fuel") },
                            { key: "q", text: qsTr("Parking"), path: MapIcons.parking, query: qsTr("parking") },
                            { key: "q", text: qsTr("Shops"), path: MapIcons.shop, query: qsTr("supermarket") }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            height: Theme.u(40)
                            width: chipLabel.implicitWidth + Theme.u(16 + 18 + 8 + 16)
                            radius: Theme.u(Theme.radiusControl)
                            color: Theme.surface2
                            border.color: Theme.borderSubtle
                            border.width: 1
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.text
                            Icon {
                                x: Theme.u(14)
                                anchors.verticalCenter: parent.verticalCenter
                                path: modelData.path
                                size: 18
                                }
                            Label {
                                id: chipLabel
                                x: Theme.u(14 + 18 + 8)
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.text
                                size: 14
                                weight: 600
                            }
                            Pressable {
                                anchors.fill: parent
                                radius: parent.radius
                                onClicked: {
                                    if (modelData.key === "saved") {
                                        sheet.savedRequested()
                                    } else {
                                        sheet.expanded = true
                                        field.text = modelData.query
                                        typing.stop()
                                        Maps.search(modelData.query)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        ScrollList {
            id: list
            visible: sheet.expanded
            anchors.top: content.bottom
            anchors.topMargin: Theme.u(8)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(8)
            clip: true
            model: Maps.results
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                width: list.width
                height: Math.max(Theme.u(64), texts.height + Theme.u(20))
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title
                Rectangle {
                    visible: row.index > 0
                    x: Theme.u(60)
                    width: parent.width - x - Theme.u(16)
                    height: 1
                    color: Theme.divider
                }
                Rectangle {
                    x: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(32)
                    height: width
                    radius: width / 2
                    color: Theme.surface3
                    Icon {
                        anchors.centerIn: parent
                        path: MapIcons.pin
                        size: 18
                        }
                }
                Column {
                    id: texts
                    x: Theme.u(60)
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - distance.width - Theme.u(28)
                    spacing: Theme.u(2)
                    Label {
                        width: parent.width
                        text: row.modelData.title
                        size: 16
                        weight: 500
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        visible: text.length > 0
                        text: [row.modelData.kind, row.modelData.address].filter(s => s && s.length > 0).join(" · ")
                        size: 13
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                    }
                }
                Label {
                    id: distance
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.distance || ""
                    size: 13
                    color: Theme.textSecondary
                }
                Pressable {
                    anchors.fill: parent
                    onClicked: {
                        Maps.showResult(row.modelData.index)
                        field.input.focus = false
                        Qt.inputMethod.hide()
                        sheet.forceActiveFocus()
                        sheet.expanded = false
                    }
                }
            }

            // Nothing found. With only the world map on the phone, streets,
            // addresses and postcodes cannot be found at all, and a line of
            // grey text read as Maps being broken: offer the map for the area
            // right here.
            Column {
                readonly property var region: Maps.suggestedRegion
                readonly property bool offering: region.id !== undefined && !Maps.searching
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.u(32)
                width: parent.width - Theme.u(48)
                spacing: Theme.u(16)
                visible: list.count === 0 && field.text.trim().length > 0
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: Maps.searching ? qsTr("Searching")
                          : parent.offering ? qsTr("Nothing found. Streets, addresses and postcodes need the map for the area.")
                          : Maps.downloadedRegions().length === 0
                            ? qsTr("Nothing found. Streets, addresses and postcodes need the map for the area, and none is on this phone yet.")
                          : qsTr("Nothing found in the maps on this phone.")
                    size: 15
                    color: Theme.textSecondary
                }
                Button {
                    visible: parent.offering
                    anchors.horizontalCenter: parent.horizontalCenter
                    readonly property bool busy: parent.region.state === "downloading" || parent.region.state === "queued"
                    style: busy ? "secondary" : "primary"
                    text: busy ? qsTr("Downloading %1, %2").arg(parent.region.name || "")
                                     .arg(Math.round((parent.region.progress || 0) * 100) + "%")
                               : qsTr("Download %1, %2").arg(parent.region.name || "").arg(parent.region.sizeText || "")
                    onClicked: if (!busy) Maps.download(parent.region.id)
                }
                Button {
                    visible: !parent.offering && !Maps.searching
                    anchors.horizontalCenter: parent.horizontalCenter
                    style: "secondary"
                    text: qsTr("Offline maps")
                    onClicked: {
                        sheet.collapse()
                        sheet.offlineMapsRequested()
                    }
                }
            }
        }
    }

    Timer {
        id: typing
        interval: 250
        onTriggered: Maps.search(field.text)
    }
}
