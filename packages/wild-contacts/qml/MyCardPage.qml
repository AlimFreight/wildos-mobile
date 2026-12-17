import QtQuick
import Wild.Ui
import WildContacts.Backend

// Your own card, and the emergency information the lock screen's
// Emergency button shows to whoever is helping you (emergency.conf, the
// same file Settings > Safety and emergency edits).
Page {
    id: page
    property var app
    property var me: ({})
    property var info: ({})
    property string removing: ""
    title: qsTr("My card")
    headerStyle: "title"

    function reload() {
        me = Pim.ownCard()
        info = Pim.emergency()
    }
    Connections { target: Pim; function onChanged() { page.reload() } }
    Component.onCompleted: reload()

    Gap { size: 10 }

    PersonPhoto {
        anchors.horizontalCenter: parent.horizontalCenter
        size: 96
        name: page.me.name || "?"
        photo: page.me.photo || ""
    }
    Gap { size: 12 }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        text: page.me.name || qsTr("Your name")
        size: 28
        weight: 600
        opacity: page.me.name ? 1 : 0.5
    }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: text.length > 0
        text: (page.me.numbers || []).map(n => n.value).join(", ")
        size: 15
        color: Theme.textSecondary
    }
    Gap { size: 16 }
    Button {
        objectName: "me-edit"
        anchors.horizontalCenter: parent.horizontalCenter
        text: page.me.name ? qsTr("Edit my card") : qsTr("Set up my card")
        style: "secondary"
        size: "medium"
        onClicked: page.app.editMe()
    }

    Gap { size: 26 }
    SectionHeader { x: Theme.u(22); text: qsTr("Emergency information") }
    Gap { size: 4 }
    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        text: qsTr("Hold the power button and tap Emergency: anyone helping you can see this and call these people without unlocking the phone.")
        size: 14
        color: Theme.textSecondary
    }
    Gap { size: 12 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "lock"
            iconStyle: "plain"
            titleWeight: 400
            title: qsTr("Show on the lock screen")
            chevron: false
            interactive: false
            Switch {
                objectName: "me-lockscreen"
                checked: !!page.info.showOnLockScreen
                onToggled: (on) => Pim.setEmergency("showOnLockScreen", on)
            }
        }
    }

    Gap { size: 12 }
    SectionHeader { x: Theme.u(22); text: qsTr("Emergency contacts") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.info.contacts || []
            ListRow {
                required property var modelData
                icon: "person"
                iconStyle: "plain"
                titleWeight: 400
                minHeight: 62
                title: modelData.name
                subtitle: modelData.number
                chevron: false
                onClicked: page.removing = modelData.number
            }
        }
        ListRow {
            objectName: "me-add-emergency"
            icon: "plus"
            iconStyle: "plain"
            iconColor: Theme.accent
            titleColor: Theme.accent
            titleWeight: 500
            title: qsTr("Add from contacts")
            chevron: false
            onClicked: page.app.pickContact(qsTr("Emergency contact"), (name, number) => Pim.addEmergencyContact(name, number))
        }
    }

    Gap { size: 12 }
    SectionHeader { x: Theme.u(22); text: qsTr("Medical information") }
    Gap { size: 8 }
    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(10)
        Repeater {
            model: [
                { key: "bloodType", label: qsTr("Blood type") },
                { key: "allergies", label: qsTr("Allergies") },
                { key: "medications", label: qsTr("Medications") },
                { key: "conditions", label: qsTr("Conditions") },
                { key: "notes", label: qsTr("Anything else a medic should know") }
            ]
            TextField {
                id: medical
                required property var modelData
                width: parent.width
                placeholder: modelData.label
                text: page.info[modelData.key] || ""
                Connections {
                    target: medical.input
                    function onEditingFinished() { Pim.setEmergency("medical/" + medical.modelData.key, medical.text) }
                }
            }
        }
        ListGroup {
            width: parent.width
            ListRow {
                icon: "info"
                iconStyle: "plain"
                titleWeight: 400
                title: qsTr("Organ donor")
                chevron: false
                interactive: false
                Switch {
                    checked: !!page.info.organDonor
                    onToggled: (on) => Pim.setEmergency("medical/organDonor", on)
                }
            }
        }
    }

    overlay: ConfirmSheet {
        open: page.removing.length > 0
        title: qsTr("Remove this emergency contact?")
        body: qsTr("They will no longer show under Emergency on the lock screen.")
        confirmText: qsTr("Remove")
        onConfirmed: { Pim.removeEmergencyContact(page.removing); page.removing = "" }
        onCancelled: page.removing = ""
    }
}
