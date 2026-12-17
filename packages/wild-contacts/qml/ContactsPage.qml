import QtQuick
import Wild.Ui
import WildContacts.Backend

// The contact list, in the Messages list's language (Conversation and
// Proto boards): a 32 point title with the gradient add button, the search
// field, your own card, favourites, then everyone A to Z under letter
// headings with an index down the right edge. With picking set it chooses
// a person and a number for another page instead.
Item {
    id: page
    property var app
    property Item pageStack
    property bool picking: false
    property string pickTitle: qsTr("Choose a contact")
    signal picked(string name, string number)

    readonly property string query: search.text.trim()
    readonly property var letters: ["A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
                                    "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "#"]
    property var favourites: []
    property var me: ({})
    property var choosing: null

    function reload() {
        const rows = Pim.list(query.length > 0 ? { search: query } : {})
        people.clear()
        for (const c of rows) {
            people.append({ contactId: c.id, name: c.name || "", photo: c.photo || "", initial: c.initial || "#",
                            detail: c.org || (c.number ? c.number : ""), starred: !!c.starred,
                            numbers: JSON.stringify(c.numbers || []) })
        }
        favourites = picking ? [] : Pim.favourites()
        me = picking ? ({}) : Pim.ownCard()
    }
    Connections { target: Pim; function onChanged() { page.reload() } }
    onQueryChanged: reload()
    Component.onCompleted: reload()

    function choose(id, name, numbersJson) {
        const nums = JSON.parse(numbersJson)
        if (!picking) {
            app.openContact(id)
        } else if (nums.length === 1) {
            picked(name, nums[0].value)
        } else if (nums.length > 1) {
            choosing = { name: name, numbers: nums }
        }
    }

    function jumpTo(letter) {
        for (let i = 0; i < people.count; i++) {
            const l = people.get(i).initial
            if (l === letter || (letter !== "#" && l !== "#" && l > letter)) {
                list.positionViewAtIndex(i, ListView.Beginning)
                return
            }
        }
        list.positionViewAtEnd()
    }

    ListModel { id: people }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        width: parent.width
        y: Theme.topInset + Theme.u(56 - 34 + 8)
        height: Theme.u(44)

        RoundButton {
            id: back
            visible: page.picking
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            onClicked: page.pageStack.pop()
        }
        Label {
            x: page.picking ? back.x + back.width + Theme.u(12) : Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            text: page.picking ? page.pickTitle : qsTr("Contacts")
            size: page.picking ? Theme.typePageTitle : 32
            weight: 600
            tracking: -0.015
            Accessible.role: Accessible.Heading
        }
        Row {
            visible: !page.picking
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(20)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(10)
            IconButton {
                objectName: "contacts-more"
                path: "M5 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8zM12 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8zM19 10.6a1.4 1.4 0 1 1 0 2.8a1.4 1.4 0 1 1 0-2.8z"
                filled: true
                iconSize: 24
                label: qsTr("More")
                onClicked: moreSheet.open = true
            }
            Item {
                objectName: "contacts-add"
                width: Theme.u(44)
                height: width
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Add contact")
                AccentFill { anchors.fill: parent }
                Icon {
                    anchors.centerIn: parent
                    name: "plus"
                    size: 22
                    color: Theme.accentInk
                }
                Pressable {
                    anchors.fill: parent
                    radius: Theme.cornerFor(width)
                    onClicked: page.app.editContact("", "")
                }
            }
        }
    }

    Rectangle {
        id: searchBox
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(14)
        height: Theme.u(50)
        radius: Theme.u(14)
        color: Theme.card
        Icon {
            id: glass
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: Theme.textSecondary
        }
        TextInput {
            id: search
            objectName: "contacts-search"
            anchors.left: glass.right
            anchors.leftMargin: Theme.u(10)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
            selectionColor: Theme.selection
            inputMethodHints: Qt.ImhNoPredictiveText
            TextSelection { input: search }
            Label {
                visible: search.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search contacts")
                size: 16
                color: Theme.textSecondary
            }
        }
    }

    ScrollList {
        id: list
        objectName: "contacts-list"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: searchBox.bottom
        anchors.topMargin: Theme.u(6)
        anchors.bottom: parent.bottom
        model: people
        refreshable: !page.picking && Pim.accounts().length > 0
        onRefresh: { list.refreshing = true; Pim.syncNow(""); refreshDone.start() }
        Timer { id: refreshDone; interval: 1500; onTriggered: list.refreshing = false }

        // Until the person scrolls, the list starts at the top even as the
        // header grows (ListView otherwise keeps the first row still).
        property bool scrolled: false
        onMovementStarted: scrolled = true

        header: Column {
            width: list.width
            visible: page.query.length === 0 && !page.picking
            height: visible ? implicitHeight : 0
            onHeightChanged: if (!list.scrolled) Qt.callLater(list.positionViewAtBeginning)

            // Your own card, at the top as on every phone.
            Item {
                width: parent.width
                height: Theme.u(84)
                PersonPhoto {
                    id: mePhoto
                    x: Theme.u(20)
                    anchors.verticalCenter: parent.verticalCenter
                    size: 56
                    name: page.me.name || "?"
                    photo: page.me.photo || ""
                }
                Column {
                    anchors.left: mePhoto.right
                    anchors.leftMargin: Theme.u(14)
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(44)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(2)
                    Label {
                        width: parent.width
                        text: page.me.name ? page.me.name : qsTr("Set up your card")
                        size: 17
                        weight: 600
                        elide: Text.ElideRight
                    }
                    Label {
                        text: qsTr("My card and emergency information")
                        size: 14
                        color: Theme.textSecondary
                    }
                }
                Icon {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(20)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron"
                    size: 20
                    opacity: 0.6
                }
                Pressable {
                    objectName: "contacts-me"
                    anchors.fill: parent
                    onClicked: page.app.openMe()
                }
            }

            // Favourites: starred people, one tap from calling.
            Item {
                width: parent.width
                visible: page.favourites.length > 0
                height: visible ? favRow.height + Theme.u(40) : 0
                SectionHeader {
                    x: Theme.u(22)
                    y: Theme.u(6)
                    text: qsTr("Favourites")
                }
                // A ScrollList, not a bare ListView: a few favourites fit
                // the width, and the bare one still slid about under a
                // sideways drag (Qt's overshoot) with nothing to scroll.
                ScrollList {
                    id: favRow
                    x: 0
                    y: Theme.u(32)
                    width: parent.width
                    height: Theme.u(92)
                    orientation: ListView.Horizontal
                    leftMargin: Theme.u(16)
                    rightMargin: Theme.u(16)
                    spacing: Theme.u(6)
                    clip: true
                    model: page.favourites
                    delegate: Item {
                        required property var modelData
                        width: Theme.u(76)
                        height: favRow.height
                        PersonPhoto {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: 60
                            name: modelData.name
                            photo: modelData.photo || ""
                        }
                        Label {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: Theme.u(68)
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: String(modelData.name).split(" ")[0]
                            size: 13
                            elide: Text.ElideRight
                        }
                        Pressable {
                            anchors.fill: parent
                            radius: Theme.u(14)
                            onClicked: page.app.openContact(modelData.id)
                        }
                    }
                }
            }
            Item { width: 1; height: Theme.u(4) }
        }

        section.property: "initial"
        section.criteria: ViewSection.FullString
        section.delegate: Item {
            required property string section
            width: list.width
            height: Theme.u(34)
            Label {
                x: Theme.u(22)
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.u(6)
                text: section
                size: 13
                weight: 600
                tracking: 0.04
                color: Theme.textSecondary
            }
        }

        delegate: Item {
            id: row
            required property string contactId
            required property string name
            required property string photo
            required property string detail
            required property string numbers
            required property bool starred
            width: list.width
            height: Theme.u(64)
            Accessible.role: Accessible.Button
            Accessible.name: name

            PersonPhoto {
                id: avatar
                x: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                size: 44
                name: row.name
                photo: row.photo
            }
            Column {
                anchors.left: avatar.right
                anchors.leftMargin: Theme.u(14)
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(40)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(2)
                Label {
                    width: parent.width
                    text: row.name
                    size: 17
                    weight: 500
                    elide: Text.ElideRight
                }
                Label {
                    width: parent.width
                    visible: text.length > 0
                    text: row.detail
                    size: 14
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                }
            }
            Icon {
                visible: row.starred
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(34)
                anchors.verticalCenter: parent.verticalCenter
                path: "M12 2.8l2.8 5.7 6.3.9-4.6 4.4 1.1 6.3L12 17.1l-5.6 3 1.1-6.3L2.9 9.4l6.3-.9z"
                size: 16
                filled: true
                color: Theme.privacyOn
            }
            Rectangle {
                x: avatar.x + avatar.width + Theme.u(14)
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.surface2
            }
            Pressable {
                anchors.fill: parent
                onClicked: page.choose(row.contactId, row.name, row.numbers)
            }
        }

        footer: Item { width: 1; height: Theme.u(24) }
    }

    // A to Z down the right edge: touch or slide to jump.
    Column {
        id: index
        visible: people.count > 12 && page.query.length === 0
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(4)
        anchors.verticalCenter: list.verticalCenter
        width: Theme.u(24)
        Repeater {
            model: page.letters
            Label {
                required property string modelData
                width: index.width
                height: Math.min(Theme.u(17), (list.height - Theme.u(20)) / page.letters.length)
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: modelData
                size: 11
                weight: 600
                color: Theme.accent
            }
        }
    }
    MouseArea {
        visible: index.visible
        anchors.fill: index
        anchors.leftMargin: -Theme.u(16)
        preventStealing: true
        function pick(y) {
            const i = Math.max(0, Math.min(page.letters.length - 1, Math.floor(y / (height / page.letters.length))))
            page.jumpTo(page.letters[i])
        }
        onPressed: (m) => pick(m.y)
        onPositionChanged: (m) => pick(m.y)
    }

    Column {
        visible: people.count === 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: searchBox.bottom
        anchors.topMargin: Theme.u(page.query.length > 0 || page.picking ? 120 : 200)
        width: parent.width - Theme.u(80)
        spacing: Theme.u(8)
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: !Pim.available ? qsTr("Contacts are not available")
                : page.query.length > 0 ? qsTr("Nobody matches") : qsTr("No contacts yet")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: page.query.length === 0
            text: !Pim.available ? qsTr("The contacts store is not running on this phone.")
                : qsTr("Add someone, bring them over from a .vcf file, or sync with your own server.")
            size: 15
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(12) }
        Button {
            visible: page.query.length === 0 && !page.picking && Pim.available
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Import from a file")
            style: "secondary"
            size: "medium"
            onClicked: page.app.openImport("")
        }
    }

    Sheet {
        id: moreSheet
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(300)
        onClosed: open = false
        ListGroup {
            width: parent.width
            ListRow {
                objectName: "contacts-import"
                icon: "download"
                title: qsTr("Import from a file")
                subtitle: qsTr(".vcf files from another phone or app")
                onClicked: { moreSheet.open = false; page.app.openImport("") }
            }
            ListRow {
                objectName: "contacts-accounts"
                icon: "restart"
                title: qsTr("Accounts and sync")
                subtitle: qsTr("Your own CardDAV and CalDAV servers")
                onClicked: { moreSheet.open = false; page.app.openAccounts() }
            }
            ListRow {
                icon: "open"
                title: qsTr("Export everyone")
                subtitle: qsTr("One .vcf file in Downloads")
                onClicked: {
                    moreSheet.open = false
                    const ids = []
                    for (let i = 0; i < people.count; i++) ids.push(people.get(i).contactId)
                    page.app.toast(ids.length === 0 ? qsTr("No contacts to export")
                        : Pim.exportToDownloads(ids, qsTr("Contacts")).length > 0 ? qsTr("Saved to Downloads") : qsTr("Could not save the file"))
                }
            }
        }
    }

    // Someone with several numbers: which one.
    Sheet {
        open: page.choosing !== null
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(120) + (page.choosing ? page.choosing.numbers.length : 0) * Theme.u(62)
        onClosed: page.choosing = null
        Label {
            text: page.choosing ? page.choosing.name : ""
            size: 20
            weight: 600
        }
        ListGroup {
            width: parent.width
            Repeater {
                model: page.choosing ? page.choosing.numbers : []
                ListRow {
                    required property var modelData
                    iconStyle: "none"
                    title: modelData.value
                    subtitle: modelData.label
                    onClicked: {
                        const n = page.choosing.name
                        page.choosing = null
                        page.picked(n, modelData.value)
                    }
                }
            }
        }
    }
}
