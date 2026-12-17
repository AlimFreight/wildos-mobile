import QtQuick
import Wild.Ui
import WildContacts.Backend
import "Glyphs.js" as Glyphs

// One person: photo, name, the App info board's three action tiles (call,
// text, email), then their numbers, emails and the rest in grouped lists.
Page {
    id: page
    property var app
    property string contactId
    property var c: ({})
    property bool confirmDelete: false
    title: ""
    headerStyle: "title"

    readonly property var numbers: c.numbers || []
    readonly property var emails: c.emails || []
    readonly property var addresses: c.addresses || []
    readonly property bool editable: !c.readOnly

    function reload() {
        c = Pim.get(contactId)
        if (!c.id && pageStack && pageStack.currentItem === page) pageStack.pop()
    }
    Connections { target: Pim; function onChanged() { page.reload() } }
    Component.onCompleted: reload()

    function birthdayText(b) {
        if (!b) return ""
        const noYear = b.startsWith("--")
        const parts = noYear ? b.slice(2).split("-") : b.split("-")
        const d = noYear ? new Date(2000, parseInt(parts[0]) - 1, parseInt(parts[1]))
                         : new Date(parseInt(parts[0]), parseInt(parts[1]) - 1, parseInt(parts[2]))
        return Qt.locale().toString(d, noYear ? "d MMMM" : "d MMMM yyyy")
    }

    Gap { size: 4 }

    PersonPhoto {
        anchors.horizontalCenter: parent.horizontalCenter
        size: 112
        name: page.c.name || ""
        photo: page.c.photo || ""
    }
    Gap { size: 14 }
    Label {
        objectName: "contact-name"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(24)
        anchors.rightMargin: Theme.u(24)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: page.c.name || ""
        size: 28
        weight: 600
        tracking: -0.01
    }
    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(24)
        anchors.rightMargin: Theme.u(24)
        horizontalAlignment: Text.AlignHCenter
        visible: text.length > 0
        text: [page.c.title || "", page.c.org || ""].filter(s => s.length > 0).join(", ")
        size: 15
        color: Theme.textSecondary
    }
    Gap { size: 22 }

    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(8)
        readonly property real tile: (width - 2 * spacing) / 3
        ActionButton {
            objectName: "contact-call"
            width: parent.tile
            text: qsTr("Call")
            path: Glyphs.call
            enabled: page.numbers.length > 0
            onClicked: Pim.open("tel:" + page.numbers[0].value.replace(/[^0-9+*#]/g, ""))
        }
        ActionButton {
            objectName: "contact-text"
            width: parent.tile
            text: qsTr("Text")
            path: Glyphs.message
            enabled: page.numbers.length > 0
            onClicked: Pim.open("sms:" + page.numbers[0].value.replace(/[^0-9+*#]/g, ""))
        }
        ActionButton {
            width: parent.tile
            text: qsTr("Email")
            path: Glyphs.mail
            enabled: page.emails.length > 0
            onClicked: Pim.open("mailto:" + page.emails[0].value)
        }
    }

    Gap { size: 20 }

    ListGroup {
        visible: page.numbers.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.numbers
            ListRow {
                required property var modelData
                iconStyle: "none"
                minHeight: 64
                title: modelData.value
                subtitle: modelData.label
                chevron: false
                onClicked: Pim.open("tel:" + modelData.value.replace(/[^0-9+*#]/g, ""))
                IconButton {
                    path: Glyphs.message
                    iconSize: 20
                    label: qsTr("Text %1").arg(modelData.value)
                    onClicked: Pim.open("sms:" + modelData.value.replace(/[^0-9+*#]/g, ""))
                }
            }
        }
    }

    Gap { size: page.numbers.length > 0 ? 12 : 0 }

    ListGroup {
        visible: page.emails.length > 0 || page.addresses.length > 0 || !!page.c.birthday
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.emails
            ListRow {
                required property var modelData
                iconStyle: "none"
                minHeight: 64
                title: modelData.value
                subtitle: qsTr("Email, %1").arg(modelData.label)
                chevron: false
                onClicked: Pim.open("mailto:" + modelData.value)
            }
        }
        Repeater {
            model: page.addresses
            ListRow {
                required property var modelData
                iconStyle: "none"
                minHeight: 64
                title: modelData.value
                subtitle: qsTr("Address, %1").arg(modelData.label)
                chevron: false
                interactive: false
            }
        }
        ListRow {
            visible: !!page.c.birthday
            iconStyle: "none"
            minHeight: 64
            title: page.birthdayText(page.c.birthday)
            subtitle: qsTr("Birthday")
            chevron: false
            interactive: false
        }
    }

    Gap { size: 12 }

    ListGroup {
        visible: (page.c.note || "").length > 0 || (page.c.groups || []).length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            visible: (page.c.note || "").length > 0
            iconStyle: "none"
            title: qsTr("Notes")
            subtitle: page.c.note || ""
            chevron: false
            interactive: false
        }
        ListRow {
            visible: (page.c.groups || []).length > 0
            iconStyle: "none"
            title: qsTr("Groups")
            subtitle: (page.c.groups || []).join(", ")
            chevron: false
            interactive: false
        }
    }

    Gap { size: 12 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "open"
            iconStyle: "plain"
            titleWeight: 400
            title: qsTr("Share contact")
            subtitle: qsTr("Saves a .vcf file to Downloads")
            chevron: false
            onClicked: {
                const path = Pim.exportToDownloads([page.contactId], page.c.name || qsTr("Contact"))
                page.app.toast(path.length > 0 ? qsTr("Saved to Downloads") : qsTr("Could not save the file"))
            }
        }
        ListRow {
            visible: page.numbers.length > 0
            icon: "warning"
            iconStyle: "plain"
            titleWeight: 400
            title: qsTr("Add to emergency contacts")
            chevron: false
            onClicked: {
                Pim.addEmergencyContact(page.c.name, page.numbers[0].value)
                page.app.toast(qsTr("%1 is an emergency contact").arg(page.c.name))
            }
        }
        ListRow {
            objectName: "contact-delete"
            visible: page.editable
            icon: "trash"
            iconStyle: "plain"
            iconColor: Theme.textDestructive
            titleWeight: 400
            titleColor: Theme.textDestructive
            title: qsTr("Delete contact")
            chevron: false
            onClicked: page.confirmDelete = true
        }
    }

    overlay: [
        Row {
            x: parent.width - width - Theme.u(16)
            y: Theme.topInset + Theme.u(14)
            spacing: Theme.u(10)
            IconButton {
                objectName: "contact-star"
                path: Glyphs.star
                filled: !!page.c.starred
                iconColor: page.c.starred ? Theme.privacyOn : Theme.textPrimary
                label: page.c.starred ? qsTr("Remove from favourites") : qsTr("Add to favourites")
                onClicked: Pim.setStarred(page.contactId, !page.c.starred)
            }
            IconButton {
                objectName: "contact-edit"
                visible: page.editable
                path: Glyphs.edit
                label: qsTr("Edit")
                onClicked: page.app.editContact(page.contactId, "")
            }
        },
        ConfirmSheet {
            open: page.confirmDelete
            title: qsTr("Delete %1?").arg(page.c.name || qsTr("this contact"))
            body: page.c.account ? qsTr("They will also be deleted from your synced address book.")
                                 : qsTr("Their numbers will show without a name in Phone and Messages.")
            confirmText: qsTr("Delete")
            onConfirmed: {
                page.confirmDelete = false
                Pim.remove(page.contactId)
                page.pageStack.pop()
            }
            onCancelled: page.confirmDelete = false
        }
    ]
}
