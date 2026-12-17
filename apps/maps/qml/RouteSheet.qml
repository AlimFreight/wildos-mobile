import QtQuick
import QtQuick.Window
import Wild.Ui

// The route before you go: how to travel, how long it takes, when you get
// there, and Start. Routes are worked out on the phone from the downloaded
// maps, so they need the maps along the way and nothing else.
Rectangle {
    id: card
    height: column.implicitHeight + Theme.u(24 + 16)
    radius: Theme.u(Theme.radiusCard)
    color: Theme.textOnLight
    border.color: Theme.border
    border.width: 1

    MouseArea { anchors.fill: parent }

    Rectangle {
        y: Theme.u(10)
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(40)
        height: Theme.u(5)
        radius: Theme.u(3)
        color: Theme.skeleton
    }

    Column {
        id: column
        x: Theme.u(16)
        y: Theme.u(24)
        width: parent.width - 2 * x
        spacing: Theme.u(14)

        Item {
            width: parent.width
            height: Math.max(heading.height, close.height)
            Column {
                id: heading
                width: parent.width - close.width - Theme.u(12)
                Label {
                    width: parent.width
                    text: Maps.routeState === "ready" ? (Maps.routeSummary.duration || "")
                          : Maps.routeState === "building" ? qsTr("Finding a route") : qsTr("No route")
                    size: 22
                    weight: 600
                }
                Label {
                    width: parent.width
                    text: Maps.routeState === "ready"
                          ? qsTr("%1 · arrive %2").arg(Maps.routeSummary.distance || "").arg(Maps.routeSummary.arrival || "")
                          : Maps.routeState === "failed" ? Maps.routeError
                          : qsTr("To %1").arg(Maps.routeSummary.destination || Maps.place.title || "")
                    size: 14
                    color: Maps.routeState === "failed" ? Theme.textDestructive : Theme.textSecondary
                    wrapMode: Text.WordWrap
                }
            }
            Rectangle {
                id: close
                anchors.right: parent.right
                width: Theme.u(36)
                height: width
                radius: width / 2
                color: Theme.surface3
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close directions")
                Icon { anchors.centerIn: parent; name: "close"; size: 16; }
                Pressable {
                    anchors.fill: parent
                    anchors.margins: -Theme.u(4)
                    radius: width / 2
                    onClicked: Maps.endRoute()
                }
            }
        }

        SegmentedControl {
            width: parent.width
            options: [["car", qsTr("Drive")], ["walk", qsTr("Walk")], ["bike", qsTr("Cycle")]]
            current: Maps.routeMode
            onPicked: (value) => Maps.setRouteMode(value)
        }

        Button {
            width: parent.width
            text: Maps.routeState === "failed" && Maps.routeError.indexOf(qsTr("location")) >= 0 ? qsTr("Find my location") : qsTr("Start")
            enabled: Maps.routeState === "ready" || (Maps.routeState === "failed" && !Maps.hasPosition)
            opacity: enabled ? 1 : 0.4
            busy: Maps.routeState === "building"
            onClicked: {
                if (Maps.routeState === "ready") {
                    Maps.startNavigation()
                } else {
                    card.Window.window.locate(qsTr("It asked because you asked for directions."))
                    retry.start()
                }
            }
        }
    }

    // Once a first position arrives, try the same route again.
    Connections {
        id: retry
        enabled: false
        target: Maps
        function start() { enabled = true }
        function onPositionChanged() {
            if (Maps.hasPosition) {
                retry.enabled = false
                Maps.setRouteMode(Maps.routeMode)
            }
        }
    }
}
