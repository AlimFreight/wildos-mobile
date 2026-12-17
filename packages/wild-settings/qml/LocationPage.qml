import QtQuick
import Wild.Ui
import WildSettings.Backend

// Location: the switch for every app (shell.conf privacy/location, the
// pull-down's Location tile), each app's answer from the permission store
// the shell's prompt writes, and what can actually find the phone.
Page {
    id: page
    title: qsTr("Location")

    readonly property var apps: Protection.permissionsRevision >= 0 ? Protection.appPermissions("location") : []
    readonly property var valueNames: ({ allow: qsTr("Allowed"), ask: qsTr("Ask each time"), block: qsTr("Not allowed") })
    readonly property bool geoclue: Sys.exists("/usr/libexec/geoclue")
    property bool gps: false
    Component.onCompleted: {
        Sys.start("mmcli", ["-L", "-J"], r => {
            let list = []
            try { list = JSON.parse(r.out)["modem-list"] || [] } catch (e) {}
            if (list.length === 0) return
            Sys.start("mmcli", ["-m", list[0], "--location-status", "-J"], m => {
                page.gps = /gps-(raw|nmea)/.test(m.out)
            })
        })
    }

    Gap { size: 16 }

    Group {
        SwitchRow {
            objectName: "location-switch"
            icon: "location"
            title: qsTr("Use location")
            subtitle: Style.locationAllowed ? qsTr("Apps ask before they use it") : qsTr("Off for every app")
            checked: Style.locationAllowed
            onToggled: (on) => Style.locationAllowed = on
        }
    }

    Heading { text: qsTr("App location permissions") }

    Group {
        visible: page.apps.length > 0
        Repeater {
            model: page.apps
            delegate: ListRow {
                required property var modelData
                iconSource: Apps.icon(modelData.appId)
                iconStyle: iconSource.toString().length > 0 ? "image" : "circle"
                icon: "apps"
                title: Apps.name(modelData.appId)
                value: Style.locationAllowed ? page.valueNames[modelData.value] : qsTr("Off")
                titleWeight: 400
                minHeight: 64
                enabled: Style.locationAllowed
                onClicked: {
                    const appId = modelData.appId
                    const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                        title: Apps.name(appId), current: modelData.value,
                        options: [
                            { value: "allow", label: qsTr("Allowed"), detail: qsTr("Can use your location without asking") },
                            { value: "ask", label: qsTr("Ask each time") },
                            { value: "block", label: qsTr("Not allowed") }
                        ]
                    })
                    p.picked.connect((v) => Protection.setAppPermission("location", appId, v))
                }
            }
        }
    }

    Note {
        visible: page.apps.length === 0
        gap: 4
        text: qsTr("No app has asked for your location yet.")
    }

    Heading { text: qsTr("How the phone finds itself") }

    Group {
        GlyphRow {
            icon: "location"
            title: qsTr("Satellite positioning")
            subtitle: page.gps ? qsTr("The modem's GPS, worked out on the phone")
                    : qsTr("Not available. This phone has no GPS Wild OS can use.")
            chevron: false
            interactive: false
        }
        GlyphRow {
            glyph: "server"
            title: qsTr("Location service")
            subtitle: page.geoclue ? qsTr("GeoClue. It may also look up nearby Wi-Fi networks online.")
                                   : qsTr("Not installed, so no app can get a position yet")
            chevron: false
            interactive: false
        }
    }

}
