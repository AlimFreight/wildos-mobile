import QtQuick
import Wild.Ui
import WildContacts.Backend

// Contacts: the list, with contact pages, editing, your own card, import
// and sync accounts pushed over it.
AppWindow {
    id: win
    title: qsTr("Contacts")
    color: Theme.bgApp
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    initialPage: Component { ContactsPage { app: win } }

    readonly property Component contactPage: Component { ContactPage { app: win } }
    readonly property Component editPage: Component { EditPage { app: win } }
    readonly property Component mePage: Component { MyCardPage { app: win } }
    readonly property Component importPage: Component { ImportPage { app: win } }
    readonly property Component accountsPage: Component { AccountsPage { app: win } }
    readonly property Component addAccountPage: Component { AddAccountPage { app: win } }
    readonly property Component pickPage: Component { ContactsPage { app: win; picking: true } }

    function openContact(id) { win.stack.push(contactPage, { contactId: id }) }
    // An empty id adds someone; number fills in their first number.
    function editContact(id, number) { win.stack.push(editPage, { contactId: id, presetNumber: number || "" }) }
    function editMe() { win.stack.push(editPage, { mine: true }) }
    function openMe() { win.stack.push(mePage, {}) }
    function openImport(file) { win.stack.push(importPage, { offered: file || "" }) }
    function openAccounts() { win.stack.push(accountsPage, {}) }
    function addAccount() { win.stack.push(addAccountPage, {}) }
    function pickContact(title, done) {
        const p = win.stack.push(pickPage, { pickTitle: title })
        p.picked.connect((name, number) => { win.stack.pop(); done(name, number) })
    }

    function toast(text) {
        toastLabel.text = text
        toastBox.opacity = 1
        toastTimer.restart()
    }

    function handle(what, value) {
        if (win.stack.depth > 1) win.stack.popTo(win.stack.pages[0])
        if (what === "new") editContact("", value)
        else if (what === "contact") openContact(value)
        else if (what === "accounts") openAccounts()
        else if (what === "me") openMe()
        else if (what === "import") openImport(value)
    }

    Connections {
        target: Launcher
        function onOpenRequested(what, value) {
            win.handle(what, value)
            win.raise()
            win.requestActivate()
        }
    }
    Component.onCompleted: Qt.callLater(() => handle(Launcher.startWhat, Launcher.startValue))

    Rectangle {
        id: toastBox
        parent: win.contentItem
        z: 100
        opacity: 0
        visible: opacity > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(40) + Theme.bottomInset
        width: Math.min(parent.width - Theme.u(40), toastLabel.implicitWidth + Theme.u(40))
        height: Theme.u(48)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface3
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Label {
            id: toastLabel
            anchors.centerIn: parent
            width: parent.width - Theme.u(40)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            size: 15
            weight: 500
        }
        Timer { id: toastTimer; interval: 2600; onTriggered: toastBox.opacity = 0 }
    }
}
