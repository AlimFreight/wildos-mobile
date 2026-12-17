import QtQuick
import Wild.Ui
import "MapIcons.js" as MapIcons

// The card for a place tapped on the map or found by search: what it is,
// whether it is open (from its OpenStreetMap opening_hours), and Directions,
// Call, Share and Save. Details scroll under the actions.
Rectangle {
    id: card
    property real maxHeight: 600
    readonly property var p: Maps.place
    signal share()

    height: Math.min(maxHeight, body.implicitHeight + Theme.u(24))
    radius: Theme.u(Theme.radiusCard)
    color: Theme.textOnLight
    border.color: Theme.border
    border.width: 1
    clip: true

    MouseArea { anchors.fill: parent }

    Rectangle {
        y: Theme.u(10)
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(40)
        height: Theme.u(5)
        radius: Theme.u(3)
        color: Theme.skeleton
    }
    MouseArea {
        property real startY: 0
        width: parent.width - closeButton.width - Theme.u(24)
        height: Theme.u(64)
        onPressed: (m) => startY = m.y
        onReleased: (m) => { if (m.y - startY > Theme.u(60)) Maps.closePlace() }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.topMargin: Theme.u(24)
        contentHeight: body.implicitHeight
        interactive: contentHeight > height
        clip: true

        Column {
            id: body
            x: Theme.u(16)
            width: card.width - 2 * x
            spacing: Theme.u(14)

            Item {
                width: parent.width
                height: titles.height
                Column {
                    id: titles
                    width: parent.width - closeButton.width - Theme.u(12)
                    spacing: Theme.u(3)
                    Label {
                        width: parent.width
                        text: card.p.title || ""
                        size: 22
                        weight: 600
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        Accessible.role: Accessible.Heading
                    }
                    Label {
                        width: parent.width
                        visible: text.length > 0
                        text: [card.p.kind, card.p.distance].filter(s => s && s.length > 0).join(" · ")
                        size: 14
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                    }
                    Label {
                        visible: text.length > 0
                        text: card.p.hoursNow || ""
                        size: 14
                        weight: 600
                        color: text.indexOf(qsTr("Open")) === 0 ? "#7fd8a6" : Theme.textDestructive
                    }
                }
                Rectangle {
                    id: closeButton
                    anchors.right: parent.right
                    width: Theme.u(36)
                    height: width
                    radius: width / 2
                    color: Theme.surface3
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close")
                    Icon { anchors.centerIn: parent; name: "close"; size: 16; }
                    Pressable {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(4)
                        radius: width / 2
                        onClicked: Maps.closePlace()
                    }
                }
            }

            Row {
                id: actions
                width: parent.width
                spacing: Theme.u(8)
                readonly property real tile: (width - 3 * spacing) / 4
                PlaceAction {
                    width: actions.tile
                    primary: true
                    visible: !card.p.isMyPosition
                    text: qsTr("Directions")
                    path: MapIcons.directions
                    onClicked: Maps.routeTo("car")
                }
                PlaceAction {
                    width: actions.tile
                    text: qsTr("Call")
                    path: Icons.phone
                    enabled: (card.p.phone || "").length > 0
                    onClicked: Maps.openExternally("tel:" + card.p.phone.replace(/\s/g, ""))
                }
                PlaceAction {
                    width: actions.tile
                    text: qsTr("Share")
                    path: MapIcons.share
                    onClicked: card.share()
                }
                PlaceAction {
                    width: actions.tile
                    text: card.p.saved ? qsTr("Saved") : qsTr("Save")
                    path: MapIcons.star
                    filled: card.p.saved === true
                    onClicked: Maps.togglePlaceSaved()
                }
            }

            ListGroup {
                width: parent.width
                visible: (card.p.address || "").length > 0 || (card.p.hours || []).length > 0
                         || (card.p.website || "").length > 0 || (card.p.phone || "").length > 0
                ListRow {
                    visible: (card.p.address || "").length > 0
                    iconStyle: "plain"
                    icon: "location"
                    title: card.p.address || ""
                    titleWeight: 400
                    chevron: false
                    interactive: false
                }
                ListRow {
                    visible: (card.p.hours || []).length > 0
                    iconStyle: "plain"
                    iconSource: ""
                    icon: "timer"
                    title: (card.p.hours || []).join("\n")
                    titleWeight: 400
                    chevron: false
                    interactive: false
                }
                ListRow {
                    visible: (card.p.phone || "").length > 0
                    iconStyle: "plain"
                    icon: "phone"
                    title: card.p.phone || ""
                    titleWeight: 400
                    chevron: false
                    onClicked: Maps.openExternally("tel:" + card.p.phone.replace(/\s/g, ""))
                }
                ListRow {
                    visible: (card.p.website || "").length > 0
                    iconStyle: "plain"
                    icon: "globe"
                    title: card.p.websiteLabel || card.p.website || ""
                    titleWeight: 400
                    chevron: false
                    onClicked: Maps.openExternally(card.p.website.indexOf("http") === 0 ? card.p.website : "https://" + card.p.website)
                }
            }

            Label {
                width: parent.width
                text: card.p.coordinates || ""
                size: 13
                color: Theme.textSecondary
                bottomPadding: Theme.u(4)
            }
        }
    }
}
