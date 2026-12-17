import QtQuick
import Wild.Ui
import WildSettings.Backend

// Camera, Microphone or Location: the switch for all apps (shell.conf
// privacy/*, the same switch as the quick controls' chips) and each app's
// own answer from the portal permission store.
Page {
    id: page
    property string resource: "camera"

    readonly property var names: ({ camera: qsTr("Camera"), microphone: qsTr("Microphone"), location: qsTr("Location") })
    readonly property var lower: ({ camera: qsTr("camera"), microphone: qsTr("microphone"), location: qsTr("location") })
    title: names[resource]

    readonly property bool allowed: resource === "camera" ? Style.cameraAllowed
                                  : resource === "microphone" ? Style.microphoneAllowed : Style.locationAllowed
    function setAllowed(on) {
        if (resource === "camera") Style.cameraAllowed = on
        else if (resource === "microphone") Style.microphoneAllowed = on
        else Style.locationAllowed = on
    }

    readonly property var apps: Protection.permissionsRevision >= 0 ? Protection.appPermissions(resource) : []
    readonly property var valueNames: ({ allow: qsTr("Allowed"), ask: qsTr("Ask each time"), block: qsTr("Off") })

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: page.resource
            title: qsTr("Let apps use the %1").arg(page.lower[page.resource])
            subtitle: page.allowed ? qsTr("Apps ask before they start") : qsTr("Off for every app")
            minHeight: 66
            chevron: false
            onClicked: page.setAllowed(!page.allowed)
            Switch {
                checked: page.allowed
                onToggled: (c) => page.setAllowed(c)
            }
        }
    }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: page.allowed
            ? qsTr("When an app wants the %1 you are asked first, and you can say once, while using the app, or keep it blocked.").arg(page.lower[page.resource])
            : qsTr("No app can use the %1, and apps that ask are told no without bothering you.").arg(page.lower[page.resource])
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Apps that have asked") }
    Gap { size: 4 }

    ListGroup {
        visible: page.apps.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.apps
            delegate: ListRow {
                required property var modelData
                iconSource: Apps.icon(modelData.appId)
                iconStyle: iconSource.toString().length > 0 ? "image" : "circle"
                icon: "apps"
                title: Apps.name(modelData.appId)
                value: page.allowed ? page.valueNames[modelData.value] : qsTr("Off")
                titleWeight: 400
                enabled: page.allowed
                onClicked: {
                    const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                        title: Apps.name(modelData.appId),
                        current: modelData.value,
                        options: [
                            { value: "allow", label: qsTr("Allowed"), detail: qsTr("Can use the %1 without asking").arg(page.lower[page.resource]) },
                            { value: "ask", label: qsTr("Ask each time"), detail: qsTr("You are asked every time") },
                            { value: "block", label: qsTr("Off"), detail: qsTr("Told no without asking you") }
                        ]
                    })
                    const appId = modelData.appId
                    p.picked.connect((v) => Protection.setAppPermission(page.resource, appId, v))
                }
            }
        }
    }

    Label {
        visible: page.apps.length === 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(6)
        text: qsTr("No app has asked for the %1 yet.").arg(page.lower[page.resource])
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
