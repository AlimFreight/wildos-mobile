import QtQuick
import Wild.Ui
import WildSettings.Backend

// Default apps: which app opens web links, phone numbers, text messages
// and the camera shortcut. Written to ~/.config/mimeapps.list.
Page {
    id: page
    title: qsTr("Default apps")

    property int revision: 0
    Connections {
        target: Apps
        function onDefaultsChanged() { page.revision++ }
        function onCountChanged() { page.revision++ }
    }

    readonly property var roles: [
        { role: "browser", title: qsTr("Browser"), glyph: "browser", what: qsTr("Opens web links") },
        { role: "phone", title: qsTr("Phone"), glyph: "phone", what: qsTr("Calls phone numbers you tap") },
        { role: "messages", title: qsTr("Messages"), glyph: "message", what: qsTr("Opens text message links") },
        { role: "camera", title: qsTr("Camera"), glyph: "photo", what: qsTr("Opens from the lock screen and a double press of power") }
    ]

    Gap { size: 16 }

    Group {
        Repeater {
            model: page.roles
            delegate: GlyphRow {
                required property var modelData
                readonly property var options: page.revision >= 0 ? Apps.candidates(modelData.role) : []
                readonly property string current: page.revision >= 0 ? Apps.defaultApp(modelData.role) : ""
                objectName: "default-" + modelData.role
                glyph: modelData.glyph
                title: modelData.title
                subtitle: options.length === 0 ? qsTr("No app installed for this")
                        : current.length > 0 ? Apps.name(current) : qsTr("Not chosen")
                chevron: options.length > 1
                interactive: options.length > 1
                onClicked: {
                    const role = modelData.role
                    const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                        title: modelData.title,
                        current: current,
                        note: modelData.what + ".",
                        options: options.map(o => ({ value: o.id, label: o.name }))
                    })
                    p.picked.connect((v) => Apps.setDefaultApp(role, v))
                }
            }
        }
    }

    Note { text: qsTr("With only one app that can do something, it is the default. Install another to choose.") }
}
