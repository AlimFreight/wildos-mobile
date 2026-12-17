import QtQuick
import Wild.Ui
import WildSettings.Backend

// Conversations: recent Messages threads, any of which can be made a
// priority conversation. Priority numbers go in notifications.conf
// "priorityConversations"; the shell shows them first and lets them
// through Do not disturb.
Page {
    id: page
    title: qsTr("Conversations")

    IniFile { id: conf; name: "notifications" }
    readonly property var priority: conf.revision >= 0 ? conf.listValue("priorityConversations") : []
    readonly property var threads: Sys.sqlite(Sys.dataDir() + "/wildos/messages/messages.db",
                                              "SELECT number, name, updated FROM threads ORDER BY updated DESC LIMIT 30")

    function setPriority(number, on) {
        let list = priority.filter(n => n !== number)
        if (on) list.push(number)
        conf.setValue("priorityConversations", list)
    }

    Gap { size: 16 }

    Group {
        visible: page.threads.length > 0
        Repeater {
            model: page.threads
            delegate: SwitchRow {
                required property var modelData
                icon: "person"
                title: modelData.name && String(modelData.name).length > 0 ? modelData.name : modelData.number
                subtitle: checked ? qsTr("Priority") : qsTr("Conversation")
                checked: page.priority.indexOf(String(modelData.number)) >= 0
                onToggled: (on) => page.setPriority(String(modelData.number), on)
            }
        }
    }

    Note {
        visible: page.threads.length === 0
        gap: 4
        text: qsTr("No conversations yet. People you text in Messages show here.")
    }
    Note {
        visible: page.threads.length > 0
        text: Sys.shellCan("priorityConversations")
            ? qsTr("Priority conversations show at the top and can reach you in Do not disturb.")
            : qsTr("Priority conversations will show at the top and reach you in Do not disturb once the shell supports it. Your choices are saved.")
    }
}
