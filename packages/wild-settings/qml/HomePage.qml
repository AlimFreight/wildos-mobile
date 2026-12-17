import QtQuick
import Wild.Ui
import WildSettings.Backend

// Settings home ("Settings: every menu" board): the title, search and the
// five cards of sections scroll together, as Android's Settings does. Each section opens its
// page of the tree (TreePage). Search finds every page and row in the tree.
Item {
    id: page
    objectName: "settings-home"
    property string title: qsTr("Settings")
    property Item pageStack
    signal back()

    function openPage(key) {
        search.input.focus = false
        Qt.inputMethod.hide()
        if (!TreeStore.openScreen(pageStack, key)) pageStack.push(Qt.resolvedUrl("TreePage.qml"), { key: key })
    }

    // The board's cards, and the icon each section uses in assets/rows.
    readonly property var groups: [["net", "devices", "computer"], ["apps", "notif", "battery", "storage"],
                                   ["sound", "display", "wallpaper", "a11y"],
                                   ["security", "location", "safety", "accounts"],
                                   ["modes", "desktop", "system", "about"]].map(g => g.filter(k => !TreeStore.pageAbsent(k)))
    readonly property var icons: ({ net: "wifi", devices: "devices", computer: "computer", apps: "apps", notif: "notifications",
                                    battery: "battery", storage: "storage", sound: "sound", display: "display",
                                    wallpaper: "style", a11y: "accessibility", security: "privacy",
                                    location: "location", safety: "safety", accounts: "passwords",
                                    modes: "modes", desktop: "desktop", system: "system", about: "about" })

    readonly property var results: TreeStore.search(search.text)

    Rectangle {
        anchors.fill: parent
        color: Theme.bgPage
    }

    component SectionRow: ListRow {
        required property string key
        objectName: "row-" + key
        title: TreeStore.pages[key] ? TreeStore.pages[key].title : key
        value: TreeStore.summary(key)
        iconSource: Qt.resolvedUrl("../assets/rows/" + page.icons[key] + ".svg")
        imageSize: 22
        chevron: true
        minHeight: 68
        verticalPadding: 13
        titleSize: 17
        onClicked: page.openPage(key)
    }

    Flickable {
        id: list
        objectName: "settings-list"
        anchors.top: parent.top
        anchors.topMargin: Theme.topInset
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset
        clip: true
        contentWidth: width
        contentHeight: top.height + Theme.u(16) + column.height + Theme.u(40)

        Column {
            id: top
            width: list.width
            Text {
                x: Theme.u(22)
                topPadding: Theme.u(30)
                text: page.title
                color: Theme.textPrimary
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(36)
                font.weight: Theme.weight(Font.DemiBold)
                font.letterSpacing: -0.02 * Theme.fs(36)
            }
            Item { width: 1; height: Theme.u(22) }
            SearchField {
                id: search
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.u(16)
                anchors.rightMargin: Theme.u(16)
                placeholder: qsTr("Search")
                onTextChanged: list.contentY = 0
            }
        }

        Column {
            id: column
            x: Theme.u(16)
            y: top.height + Theme.u(16)
            width: list.width - Theme.u(32)
            spacing: Theme.u(16)

            Repeater {
                model: search.text.trim().length >= 2 ? [] : page.groups
                ListGroup {
                    required property var modelData
                    width: column.width
                    Repeater {
                        model: modelData
                        SectionRow { required property string modelData; key: modelData }
                    }
                }
            }

            ListGroup {
                visible: search.text.trim().length >= 2 && page.results.length > 0
                width: column.width
                Repeater {
                    model: page.results
                    ListRow {
                        required property var modelData
                        title: modelData.title
                        value: modelData.where
                        chevron: true
                        onClicked: page.openPage(modelData.page)
                    }
                }
            }
            Label {
                visible: search.text.trim().length >= 2 && page.results.length === 0
                x: Theme.u(6)
                text: qsTr("No results")
                size: 15
                color: Theme.textSecondary
            }
        }
    }
}
