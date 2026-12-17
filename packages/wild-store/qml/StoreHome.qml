import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// The Store as the Store board has it: four tabs over a bottom bar,
// Discover, Categories, Updates (with how many are waiting) and Library.
// The tab shown has a filled rounded square behind its icon. Each tab is
// made the first time it is opened and kept, so it holds its place.
Item {
    id: home
    property int tab: 0
    // The tabs opened so far.
    property var opened: [true, false, false, false]
    onTabChanged: if (!opened[tab]) {
        const o = opened.slice()
        o[tab] = true
        opened = o
    }

    readonly property var tabs: [
        { title: qsTr("Discover"), path: "M4 11l8-6.5 8 6.5V20h-5v-5h-6v5H4z" },
        { title: qsTr("Categories"), path: "M5.5 4h4A1.5 1.5 0 0 1 11 5.5v4A1.5 1.5 0 0 1 9.5 11h-4A1.5 1.5 0 0 1 4 9.5v-4A1.5 1.5 0 0 1 5.5 4zM14.5 4h4A1.5 1.5 0 0 1 20 5.5v4A1.5 1.5 0 0 1 18.5 11h-4A1.5 1.5 0 0 1 13 9.5v-4A1.5 1.5 0 0 1 14.5 4zM5.5 13h4A1.5 1.5 0 0 1 11 14.5v4A1.5 1.5 0 0 1 9.5 20h-4A1.5 1.5 0 0 1 4 18.5v-4A1.5 1.5 0 0 1 5.5 13zM14.5 13h4A1.5 1.5 0 0 1 20 14.5v4A1.5 1.5 0 0 1 18.5 20h-4A1.5 1.5 0 0 1 13 18.5v-4A1.5 1.5 0 0 1 14.5 13z" },
        { title: qsTr("Updates"), path: "M12 4v11M7 10.5l5 5 5-5M5 20h14" },
        { title: qsTr("Library"), path: "M5 4v16M10 4v16M15 5l4 15" }
    ]

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: views
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bar.top
        clip: true

        Loader {
            anchors.fill: parent
            active: true
            visible: home.tab === 0
            sourceComponent: StorePage {}
        }
        Loader {
            anchors.fill: parent
            active: home.opened[1]
            visible: home.tab === 1
            sourceComponent: CategoriesPage {}
        }
        Loader {
            anchors.fill: parent
            active: home.opened[2]
            visible: home.tab === 2
            sourceComponent: UpdatesPage { headerStyle: "large" }
        }
        Loader {
            anchors.fill: parent
            active: home.opened[3]
            visible: home.tab === 3
            sourceComponent: LibraryPage {}
        }
    }

    // The bottom bar (Store board): #121418, the four tabs spread out, 8
    // above and 26 below.
    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(8) + tabRow.height + Theme.u(26)
        color: "#121418"

        Row {
            id: tabRow
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(8)
            spacing: (bar.width - Theme.u(16) - 4 * Theme.u(84)) / 3
            Repeater {
                model: home.tabs
                delegate: Item {
                    id: tabItem
                    required property var modelData
                    required property int index
                    readonly property bool current: home.tab === index
                    width: Theme.u(84)
                    height: Theme.u(32 + 4) + label.height
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData.title
                    Accessible.selected: current

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.u(56)
                        height: Theme.u(32)
                        radius: Theme.u(10)
                        color: tabItem.current ? Theme.accent : "transparent"
                        Icon {
                            anchors.centerIn: parent
                            path: tabItem.modelData.path
                            size: 22
                            strokeWidth: 1.8
                            color: tabItem.current ? "#13161b" : Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.65)
                        }
                    }
                    // How many updates are waiting, on the Updates tab.
                    Rectangle {
                        visible: tabItem.index === 2 && Store.updateCount > 0
                        x: Theme.u(50)
                        y: -Theme.u(2)
                        height: Theme.u(18)
                        width: Math.max(height, count.implicitWidth + Theme.u(8))
                        radius: Theme.u(6)
                        color: "#e5484d"
                        Label {
                            id: count
                            anchors.centerIn: parent
                            text: Store.updateCount
                            size: 11
                            weight: 700
                        }
                    }
                    Label {
                        id: label
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(32 + 4)
                        text: tabItem.modelData.title
                        size: 12
                        weight: 600
                        color: tabItem.current ? Theme.textPrimary : Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.65)
                    }
                    TapHandler { onTapped: home.tab = tabItem.index }
                }
            }
        }
    }
}
