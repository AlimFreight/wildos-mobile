import QtQuick
import QtQuick.Window
import Wild.Ui
import "MapIcons.js" as MapIcons

// The full-screen map with what floats over it. At the bottom, one card at
// a time: search, a place, a route, or (while guiding) the trip; the
// engine is told how much of the map they cover so the selection and the
// route stay in sight.
Item {
    id: screen
    property Item pageStack
    readonly property var app: Window.window

    // What the bottom card is showing.
    readonly property string mode: Maps.navigating ? "navigate"
                                 : Maps.routeState !== "idle" ? "route"
                                 : Maps.placeOpen ? "place" : "search"

    MapView {
        id: map
        anchors.fill: parent
        visibleArea: Qt.rect(0, topClear, width, Math.max(Theme.u(120), bottomClear - topClear))
        readonly property real topClear: banner.visible ? banner.y + banner.height
                                       : devBanner.visible ? devBanner.y + devBanner.height
                                       : Theme.topInset
        readonly property real bottomClear: {
            switch (screen.mode) {
            case "navigate": return tripBar.y
            case "route": return route.y
            case "place": return place.y
            default: return offer.visible ? offer.y : search.cardTop
            }
        }
    }

    // DEVELOPMENT ONLY: says plainly that the position is not real.
    Rectangle {
        id: devBanner
        visible: Maps.simulatedLocation && !Maps.navigating
        x: Theme.u(16)
        y: Theme.topInset + Theme.u(8)
        width: parent.width - 2 * x
        height: Theme.u(40)
        radius: Theme.u(Theme.radiusBanner)
        color: Theme.privacyOn
        Label {
            anchors.centerIn: parent
            text: qsTr("Simulated location, for development only")
            size: 14
            weight: 600
            color: Theme.privacyOnText
        }
    }

    NavigationBanner {
        id: banner
        visible: Maps.navigating
        x: Theme.u(8)
        y: Theme.topInset + Theme.u(6) + (Maps.simulatedLocation ? Theme.u(30) : 0)
        width: parent.width - 2 * x
    }
    Rectangle {
        visible: Maps.navigating && Maps.simulatedLocation
        x: Theme.u(8)
        y: Theme.topInset + Theme.u(4)
        width: parent.width - 2 * x
        height: Theme.u(26)
        radius: Theme.u(8)
        color: Theme.privacyOn
        Label {
            anchors.centerIn: parent
            text: qsTr("Simulated location, for development only")
            size: 12
            weight: 600
            color: Theme.privacyOnText
        }
    }

    MapButton {
        id: menuButton
        visible: screen.mode === "search"
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        y: (devBanner.visible ? devBanner.y + devBanner.height : Theme.topInset) + Theme.u(10)
        path: MapIcons.more
        label: qsTr("More")
        iconSize: 24
        onClicked: menu.open = true
    }

    Column {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: parent.height - map.bottomClear + Theme.u(12)
        spacing: Theme.u(12)
        visible: screen.mode !== "search" || !search.expanded

        MapButton {
            path: MapIcons.navigate
            label: qsTr("Show where I am")
            active: Maps.positionMode !== "none"
            opacity: screen.app && screen.app.locating ? 0.6 : 1
            onClicked: {
                if (!Maps.hasPosition) {
                    screen.app.locate(qsTr("It asked because you tapped Show where I am."))
                }
                Maps.nextPositionMode()
            }
        }
    }

    // The engine's own attribution is off; this one stays on screen, as the
    // ODbL asks of a map made from OpenStreetMap.
    Label {
        x: Theme.u(14)
        y: map.bottomClear - height - Theme.u(8)
        visible: screen.mode !== "navigate" && !(screen.mode === "search" && search.expanded)
        text: qsTr("© OpenStreetMap contributors")
        size: 11
        color: Theme.textSecondary
        style: Text.Outline
        styleColor: "#80000000"
        MouseArea {
            anchors.fill: parent
            anchors.margins: -Theme.u(10)
            onClicked: screen.pageStack.push(Qt.resolvedUrl("AboutPage.qml"))
        }
    }

    // Where the map has no detail, offer the map for it, with its size.
    Rectangle {
        id: offer
        readonly property var region: Maps.suggestedRegion
        visible: screen.mode === "search" && !search.expanded && region.id !== undefined
        x: Theme.u(8)
        width: parent.width - 2 * x
        y: search.cardTop - height - Theme.u(8)
        height: Theme.u(64)
        radius: Theme.u(Theme.radiusCard)
        color: Theme.textOnLight
        border.color: Theme.border
        border.width: 1
        Column {
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - x - offerButton.width - Theme.u(28)
            Label {
                width: parent.width
                text: offer.region.state === "downloading" || offer.region.state === "queued"
                      ? qsTr("Downloading %1").arg(offer.region.name || "")
                      : offer.region.state === "update" ? qsTr("Update %1").arg(offer.region.name || "")
                      : qsTr("Download %1").arg(offer.region.name || "")
                size: 15
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                text: offer.region.state === "downloading"
                      ? qsTr("%1 of %2").arg(Math.round((offer.region.progress || 0) * 100) + "%").arg(offer.region.sizeText || "")
                      : qsTr("%1, for detail and offline search").arg(offer.region.sizeText || "")
                size: 13
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }
        Button {
            id: offerButton
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(104)
            size: "small"
            style: offer.region.state === "downloading" || offer.region.state === "queued" ? "secondary" : "primary"
            text: offer.region.state === "downloading" || offer.region.state === "queued" ? qsTr("Cancel") : qsTr("Download")
            onClicked: offer.region.state === "downloading" || offer.region.state === "queued"
                       ? Maps.cancelDownload(offer.region.id) : Maps.download(offer.region.id)
        }
    }

    SearchSheet {
        id: search
        anchors.fill: parent
        visible: screen.mode === "search"
        onSavedRequested: screen.pageStack.push(Qt.resolvedUrl("SavedPage.qml"))
        onOfflineMapsRequested: screen.pageStack.push(Qt.resolvedUrl("OfflineMapsPage.qml"))
    }

    PlaceCard {
        id: place
        visible: screen.mode === "place"
        x: Theme.u(8)
        width: parent.width - 2 * x
        y: parent.height - height - Theme.u(8)
        maxHeight: parent.height * 0.62
        onShare: shareSheet.open = true
    }

    RouteSheet {
        id: route
        visible: screen.mode === "route"
        x: Theme.u(8)
        width: parent.width - 2 * x
        y: parent.height - height - Theme.u(8)
    }

    // While guiding: time and distance left, and the way out.
    Rectangle {
        id: tripBar
        visible: screen.mode === "navigate"
        x: Theme.u(8)
        width: parent.width - 2 * x
        height: Theme.u(84)
        y: parent.height - height - Theme.u(8)
        radius: Theme.u(Theme.radiusCard)
        color: Theme.textOnLight
        border.color: Theme.border
        border.width: 1
        Column {
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            Label {
                text: Maps.guidance.finished ? qsTr("You have arrived") : (Maps.guidance.duration || "")
                size: 22
                weight: 600
            }
            Label {
                text: Maps.guidance.finished ? (Maps.routeSummary.destination || "")
                      : qsTr("%1 · arrive %2").arg(Maps.guidance.remaining || "").arg(Maps.guidance.arrival || "")
                size: 14
                color: Theme.textSecondary
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(14)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(10)
            MapButton {
                visible: Maps.voiceAvailable
                anchors.verticalCenter: parent.verticalCenter
                path: Maps.voice ? Icons.speaker : Icons.speakerOff
                label: Maps.voice ? qsTr("Mute directions") : qsTr("Speak directions")
                onClicked: Maps.voice = !Maps.voice
            }
            Button {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(84)
                size: "medium"
                style: "destructive"
                text: qsTr("End")
                onClicked: Maps.endRoute()
            }
        }
    }

    // The menu behind the dots: saved places, offline maps, about.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: menu.open ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; onClicked: menu.open = false }
    }
    Sheet {
        id: menu
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(262)
        onClosed: open = false
        ListGroup {
            width: parent.width
            ListRow {
                title: qsTr("Saved places")
                iconStyle: "plain"
                iconSource: ""
                icon: "location"
                onClicked: { menu.open = false; screen.pageStack.push(Qt.resolvedUrl("SavedPage.qml")) }
            }
            ListRow {
                title: qsTr("Offline maps")
                iconStyle: "plain"
                icon: "download"
                value: Maps.formatBytes(Maps.downloadedBytes)
                onClicked: { menu.open = false; screen.pageStack.push(Qt.resolvedUrl("OfflineMapsPage.qml")) }
            }
            ListRow {
                title: qsTr("About Maps")
                iconStyle: "plain"
                icon: "info"
                onClicked: { menu.open = false; screen.pageStack.push(Qt.resolvedUrl("AboutPage.qml")) }
            }
        }
    }

    // Sharing a place, as far as level 1 allows: there is no share service
    // between apps yet (docs/platform.md), so the place goes to the
    // clipboard, ready to paste into any app.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: shareSheet.open ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; onClicked: shareSheet.open = false }
    }
    Sheet {
        id: shareSheet
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(270)
        onClosed: open = false
        Column {
            width: parent.width
            spacing: Theme.u(2)
            Label {
                width: parent.width
                text: Maps.place.title || ""
                size: 20
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                text: Maps.place.address || Maps.place.coordinates || ""
                size: 14
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
        }
        ListGroup {
            width: parent.width
            ListRow {
                title: qsTr("Copy address and map link")
                iconStyle: "plain"
                icon: "link"
                chevron: false
                onClicked: { Maps.copyPlace(); shareSheet.open = false }
            }
            ListRow {
                title: qsTr("Copy coordinates")
                iconStyle: "plain"
                icon: "location"
                chevron: false
                onClicked: { Maps.copyCoordinates(); shareSheet.open = false }
            }
        }
    }

    function dropKeyboard() {
        screen.focus = true
        screen.forceActiveFocus()
        Qt.inputMethod.hide()
    }

    // Back closes the card that is open before it closes the app.
    Component.onCompleted: BackHandlers.add(screen, () => {
        if (Maps.navigating) return false
        if (Maps.routeState !== "idle") { Maps.endRoute(); return true }
        if (Maps.placeOpen) { Maps.closePlace(); return true }
        if (search.expanded) { search.collapse(); return true }
        return false
    })
    Component.onDestruction: BackHandlers.remove(screen)

    // A short word after an action ("Saved", "Copied").
    Rectangle {
        id: toast
        property string text
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.topInset + Theme.u(64)
        width: toastLabel.implicitWidth + Theme.u(32)
        height: Theme.u(40)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface3
        opacity: 0
        Label { id: toastLabel; anchors.centerIn: parent; text: toast.text; size: 15; weight: 600 }
        SequentialAnimation {
            id: toastAnim
            NumberAnimation { target: toast; property: "opacity"; to: 1; duration: Theme.fadeMs }
            PauseAnimation { duration: 1400 }
            NumberAnimation { target: toast; property: "opacity"; to: 0; duration: Theme.fadeMs }
        }
    }
    Connections {
        target: Maps
        function onNotice(text) { toast.text = text; toastAnim.restart() }
        // A place or a route replaces the search card: take the focus off
        // the search field so the keyboard goes with it.
        function onPlaceChanged() { if (Maps.placeOpen) screen.dropKeyboard() }
        function onRouteChanged() { if (Maps.routeState !== "idle") screen.dropKeyboard() }
    }

    // Saying why there is no position, once, where it matters.
    Banner {
        visible: screen.app && screen.app.locationError.length > 0 && screen.mode === "search" && !search.expanded
        x: Theme.u(16)
        width: parent.width - 2 * x
        y: (devBanner.visible ? devBanner.y + devBanner.height : Theme.topInset) + Theme.u(68)
        tone: "attention"
        title: qsTr("No location")
        body: {
            switch (screen.app ? screen.app.locationError : "") {
            case "denied": return qsTr("Maps is not allowed to use your location. You can change that in Settings, Privacy and security.")
            case "switched-off": return qsTr("Location is switched off for all apps. Turn it on in quick controls.")
            case "absent": return qsTr("This phone cannot find where it is right now.")
            default: return qsTr("Your location could not be found.")
            }
        }
        interactive: true
        onClicked: screen.app.locationError = ""
    }
}
