import QtQuick
import Wild.Ui
import WildSettings.Backend

// One switch per app: off puts the app's desktop id in notifications.conf
// "blocked", and the shell drops what it sends.
Page {
    id: page
    title: qsTr("App notifications")

    IniFile { id: conf; name: "notifications" }
    readonly property var blocked: conf.revision >= 0 ? conf.listValue("blocked") : []

    function setAllowed(id, on) {
        let list = blocked.filter(b => b !== id)
        if (!on) list.push(id)
        conf.setValue("blocked", list)
    }

    Gap { size: 16 }

    SearchField {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: qsTr("Find an app")
    }

    Gap { size: 14 }

    Group {
        verticalPadding: 4
        Repeater {
            model: Apps
            delegate: ListRow {
                id: appRow
                required property string appKey
                required property string name
                required property string icon
                readonly property bool allowed: page.blocked.indexOf(appKey) < 0
                visible: search.text.length === 0 || name.toLowerCase().indexOf(search.text.toLowerCase().trim()) >= 0
                iconSource: icon
                title: name
                subtitle: allowed ? qsTr("On") : qsTr("Off")
                minHeight: 64
                chevron: false
                onClicked: page.setAllowed(appKey, !allowed)
                Switch {
                    checked: appRow.allowed
                    onToggled: (c) => page.setAllowed(appRow.appKey, c)
                }
            }
        }
    }

    Note { text: qsTr("An app that is off can still show its own windows and ring for calls; only its notifications are dropped.") }
}
