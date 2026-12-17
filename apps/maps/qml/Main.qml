import QtQuick
import Wild.Ui
import Wild.Platform

// Wild OS Maps: OpenStreetMap on the phone, drawn and routed by the CoMaps
// engine, searched offline, private by default. The map is the first page;
// saved places and offline maps are pages pushed over it.
AppWindow {
    id: win
    title: qsTr("Maps")
    color: Theme.bgApp
    initialPage: Component { MapScreen { } }

    // The location comes only from the platform's broker, which asks the
    // person the first time (docs/platform.md). Navigation asks again as
    // soon as each answer arrives, so fixes keep coming while guiding.
    property string locationError: ""
    property bool locating: false

    function locate(reason) {
        if (Maps.simulatedLocation) {
            Maps.startSimulatedLocation()
            return
        }
        locating = true
        location.request(reason)
    }

    Location {
        id: location
        onLocated: (latitude, longitude, accuracy) => {
            win.locating = false
            win.locationError = ""
            Maps.setPosition(latitude, longitude, accuracy)
            if (Maps.navigating) {
                again.start()
            }
        }
        onFailed: (error) => {
            win.locating = false
            win.locationError = error
            Maps.positionUnavailable()
            if (Maps.navigating && error === "absent") {
                again.start()
            }
        }
    }
    Timer {
        id: again
        interval: 1000
        onTriggered: if (Maps.navigating && !Maps.simulatedLocation) location.request(qsTr("It asked because you are following directions."))
    }
    Connections {
        target: Maps
        function onWantsPositionChanged(continuous) {
            if (continuous && !Maps.simulatedLocation) {
                location.request(qsTr("It asked because you started directions."))
            }
        }
    }
}
