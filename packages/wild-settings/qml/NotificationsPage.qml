import QtQuick
import Wild.Ui
import WildSettings.Backend

// Notifications: which apps may notify, history, priority conversations,
// the lock screen and Do not disturb. The choices live in
// ~/.config/wildos/notifications.conf, which the shell applies
// (docs/settings-keys.md). Each part says plainly when the running shell
// does not apply it yet: the shell lists what it supports in its
// capabilities file.
Page {
    id: page
    title: qsTr("Notifications")

    IniFile { id: conf; name: "notifications" }
    IniFile { id: shell; name: "shell" }

    readonly property bool canBlock: Sys.shellCan("notificationBlocking")
    readonly property bool canHistory: Sys.shellCan("notificationHistory")
    readonly property bool canPriority: Sys.shellCan("priorityConversations")
    readonly property var blocked: conf.revision >= 0 ? conf.listValue("blocked") : []
    readonly property bool history: conf.revision >= 0 && conf.boolValue("history", false)
    readonly property bool dnd: shell.revision >= 0 && shell.boolValue("doNotDisturb", false)

    readonly property string lockText: Style.lockNotifications === "show-all" ? qsTr("Show everything")
                                     : Style.lockNotifications === "hide-details" ? qsTr("Hide what they say")
                                     : qsTr("Show how many")

    Gap { size: 16 }

    Group {
        GlyphRow {
            objectName: "notifications-apps"
            glyph: "grid"
            title: qsTr("App notifications")
            subtitle: page.blocked.length === 0 ? qsTr("Every app can notify you")
                    : page.blocked.length === 1 ? qsTr("Off for 1 app") : qsTr("Off for %1 apps").arg(page.blocked.length)
            onClicked: page.pageStack.push(Qt.resolvedUrl("NotificationAppsPage.qml"))
        }
        GlyphRow {
            objectName: "notifications-history"
            glyph: "history"
            title: qsTr("Notification history")
            subtitle: page.history ? qsTr("On, the last 24 hours") : qsTr("Off")
            onClicked: page.pageStack.push(Qt.resolvedUrl("NotificationHistoryPage.qml"))
        }
        GlyphRow {
            objectName: "notifications-conversations"
            glyph: "message"
            title: qsTr("Conversations")
            subtitle: qsTr("Priority people from Messages")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ConversationsPage.qml"))
        }
    }

    Heading { text: qsTr("Privacy and quiet") }

    Group {
        ListRow {
            icon: "lock"
            minHeight: 66
            title: qsTr("On the lock screen")
            subtitle: page.lockText
            onClicked: page.pageStack.push(Qt.resolvedUrl("StyleLockPage.qml"))
        }
        GlyphRow {
            icon: "moon"
            title: qsTr("Do not disturb")
            subtitle: page.dnd ? qsTr("On") : qsTr("Off")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ModesPage.qml"))
        }
    }

    Note {
        visible: !page.canBlock || !page.canHistory
        text: qsTr("This version of the Wild OS shell does not apply app switches or history yet. Your choices are saved and take effect when it does.")
    }
}
