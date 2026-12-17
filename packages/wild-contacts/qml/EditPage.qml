import QtQuick
import Wild.Ui
import WildContacts.Backend

// Adding or editing a person, or your own card (mine). Only what was typed
// is saved; the rest of the card, as another phone or server wrote it,
// stays as it was (wild-pim keeps it).
Page {
    id: page
    property var app
    property string contactId
    property string presetNumber
    property bool mine: false
    property var c: ({})
    property var books: []
    property string book: ""
    title: mine ? qsTr("My card") : contactId.length > 0 ? qsTr("Edit contact") : qsTr("New contact")
    headerStyle: "title"

    readonly property bool canSave: given.text.trim().length > 0 || family.text.trim().length > 0
                                    || org.text.trim().length > 0 || numbers.entries.some(e => e.value.trim().length > 0)

    Component.onCompleted: {
        c = mine ? Pim.ownCard() : contactId.length > 0 ? Pim.get(contactId) : ({})
        given.text = c.given || (c.family ? "" : (c.name || ""))
        family.text = c.family || ""
        org.text = c.org || ""
        numbers.entries = (c.numbers || []).length > 0 ? c.numbers
            : presetNumber.length > 0 ? [{ label: "mobile", value: presetNumber }] : [{ label: "mobile", value: "" }]
        emails.entries = c.emails || []
        addresses.entries = c.addresses || []
        birthday.text = birthdayIn(c.birthday || "")
        note.text = c.note || ""
        groups.text = (c.groups || []).join(", ")
        books = mine ? [] : Pim.books().filter(b => !b.readOnly)
        book = c.book || (books.length > 0 ? books.find(b => b.account !== "")?.id || "local" : "local")
    }

    // People type dates the way their country writes them; the card keeps
    // YYYY-MM-DD, or --MM-DD without a year.
    function birthdayIn(b) {
        if (!b) return ""
        if (b.startsWith("--")) { const p = b.slice(2).split("-"); return p[1] + "/" + p[0] }
        const p = b.split("-")
        return p[2] + "/" + p[1] + "/" + p[0]
    }
    function birthdayOut(t) {
        const m = t.trim().match(/^(\d{1,2})[\/. -](\d{1,2})(?:[\/. -](\d{4}))?$/)
        if (!m) return ""
        const dd = ("0" + m[1]).slice(-2), mm = ("0" + m[2]).slice(-2)
        return m[3] ? m[3] + "-" + mm + "-" + dd : "--" + mm + "-" + dd
    }

    function save() {
        const card = {
            given: given.text.trim(), family: family.text.trim(), org: org.text.trim(),
            numbers: numbers.entries.filter(e => e.value.trim().length > 0),
            emails: emails.entries.filter(e => e.value.trim().length > 0),
            addresses: addresses.entries.filter(e => e.value.trim().length > 0),
            birthday: birthdayOut(birthday.text), note: note.text,
            groups: groups.text.split(",").map(s => s.trim()).filter(s => s.length > 0)
        }
        if (mine) {
            Pim.saveOwnCard(card)
            pageStack.pop()
            return
        }
        if (contactId.length > 0) card.id = contactId
        else card.book = book
        const id = Pim.save(card)
        pageStack.pop()
        if (contactId.length === 0 && id.length > 0) app.openContact(id)
    }

    Gap { size: 18 }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(10)

        TextField { id: given; objectName: "edit-given"; width: parent.width; placeholder: qsTr("First name") }
        TextField { id: family; objectName: "edit-family"; width: parent.width; placeholder: qsTr("Last name") }
        TextField { id: org; width: parent.width; placeholder: qsTr("Company") }

        SectionHeader { text: qsTr("Phone"); topPadding: Theme.u(14) }
        EntryList {
            id: numbers
            objectName: "edit-numbers"
            width: parent.width
            labels: ["mobile", "home", "work", "main", "other"]
            placeholder: qsTr("Phone number")
            addText: qsTr("Add a number")
            hints: Qt.ImhDialableCharactersOnly
        }

        SectionHeader { text: qsTr("Email"); topPadding: Theme.u(14) }
        EntryList {
            id: emails
            width: parent.width
            labels: ["home", "work", "other"]
            placeholder: qsTr("Email address")
            addText: qsTr("Add an email")
            hints: Qt.ImhEmailCharactersOnly
        }

        SectionHeader { text: qsTr("Address"); topPadding: Theme.u(14) }
        EntryList {
            id: addresses
            width: parent.width
            labels: ["home", "work", "other"]
            placeholder: qsTr("Street, town, postcode")
            addText: qsTr("Add an address")
        }

        SectionHeader { text: qsTr("More"); topPadding: Theme.u(14) }
        TextField {
            id: birthday
            width: parent.width
            placeholder: qsTr("Birthday, day/month/year")
            inputMethodHints: Qt.ImhPreferNumbers
        }
        TextField { id: note; width: parent.width; placeholder: qsTr("Notes") }
        TextField {
            id: groups
            visible: !page.mine
            width: parent.width
            placeholder: qsTr("Groups, with commas between")
        }

        SectionHeader {
            visible: page.books.length > 1 && page.contactId.length === 0
            text: qsTr("Save to")
            topPadding: Theme.u(14)
        }
        ListGroup {
            visible: page.books.length > 1 && page.contactId.length === 0
            width: parent.width
            Repeater {
                model: page.books
                ListRow {
                    required property var modelData
                    iconStyle: "none"
                    title: modelData.name
                    subtitle: modelData.accountTitle || qsTr("Only on this phone")
                    chevron: false
                    onClicked: page.book = modelData.id
                    Icon {
                        visible: page.book === modelData.id
                        name: "check"
                        size: 20
                        color: Theme.accent
                    }
                }
            }
        }
    }

    overlay: Button {
        objectName: "edit-save"
        x: parent.width - width - Theme.u(16)
        y: Theme.topInset + Theme.u(16)
        text: qsTr("Save")
        size: "small"
        enabled: page.canSave || page.mine
        onClicked: page.save()
    }
}
