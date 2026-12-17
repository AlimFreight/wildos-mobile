import QtQuick
import Wild.Ui
import Zignal

// Account, privacy and notification choices, and what this app is.
Page {
    id: page
    property var app
    title: qsTr("Settings")
    property var devices: []

    Component.onCompleted: if (Signal.primary) Signal.command({ op: "devices" }, function (r) { page.devices = r.devices || [] })

    SectionHeader { x: Theme.u(22); text: qsTr("Account") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: Signal.primary ? qsTr("This phone is your main Signal device") : qsTr("Linked to your Signal phone")
            subtitle: (Signal.primary ? qsTr("No registration lock: Signal PIN is not supported yet") : "")
                + (Signal.staging ? qsTr(" (Signal's test servers)") : "")
            icon: "phone"
            chevron: false
            interactive: false
        }
        Repeater {
            model: page.devices.filter(d => d.id !== 1)
            delegate: ListRow {
                required property var modelData
                title: modelData.name || qsTr("Linked device")
                subtitle: qsTr("Last active %1").arg(Qt.formatDate(new Date(modelData.lastSeen), "d MMM yyyy"))
                icon: "link"
                chevron: false
                interactive: false
            }
        }
    }

    Gap { size: 24 }
    SectionHeader { x: Theme.u(22); text: qsTr("Privacy") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Read receipts")
            subtitle: qsTr("Off: people do not see when you read, and you do not see when they do")
            chevron: false
            Switch { checked: Prefs.readReceipts; onToggled: (c) => Prefs.readReceipts = c }
            onClicked: Prefs.readReceipts = !Prefs.readReceipts
        }
        ListRow {
            title: qsTr("Typing indicators")
            subtitle: qsTr("Off: nobody sees you typing, and you do not see them")
            chevron: false
            Switch { checked: Prefs.typingIndicators; onToggled: (c) => Prefs.typingIndicators = c }
            onClicked: Prefs.typingIndicators = !Prefs.typingIndicators
        }
    }

    Gap { size: 24 }
    SectionHeader { x: Theme.u(22); text: qsTr("Notifications") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Show name and message")
            subtitle: qsTr("Off: notifications say only New message")
            chevron: false
            Switch { checked: Prefs.notificationContent; onToggled: (c) => Prefs.notificationContent = c }
            onClicked: Prefs.notificationContent = !Prefs.notificationContent
        }
    }

    Gap { size: 24 }
    SectionHeader { x: Theme.u(22); text: qsTr("About") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: Branding.appName + " " + Branding.version
            subtitle: qsTr("An independent app for the Signal network, not made or supported by Signal. Built on libsignal (Signal), presage and Flare's service layer.")
            icon: "info"
            chevron: false
            interactive: false
        }
        ListRow {
            title: qsTr("Licence")
            subtitle: qsTr("GNU Affero General Public License 3.0. You may have its complete source code; the licence and credits come with the app.")
            icon: "text"
            chevron: false
            interactive: false
        }
        ListRow {
            title: qsTr("Signal's terms")
            subtitle: "signal.org/legal"
            icon: "globe"
            onClicked: Shell.openUrl("https://signal.org/legal/")
        }
    }
}
