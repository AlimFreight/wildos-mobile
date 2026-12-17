import QtQuick
import Wild.Ui
import WildClock.Backend

// The three tabs with a bar along the bottom, in the Store's pattern: the
// tab shown has a filled rounded square behind its icon.
Item {
    id: home
    property var app
    property Item pageStack
    property int tab: 0

    readonly property var tabs: [
        { title: qsTr("Alarms"), path: "M12 7a7 7 0 1 1 0 14a7 7 0 1 1 0 -14zM12 10.5V14l2.5 1.5M5 3.5L2.5 6M19 3.5L21.5 6" },
        { title: qsTr("Timer"), path: "M9 2h6M12 8a7 7 0 1 1 0 14a7 7 0 1 1 0 -14zM12 11.5V15" },
        { title: qsTr("Stopwatch"), path: "M12 6a7.5 7.5 0 1 1 0 15a7.5 7.5 0 1 1 0 -15zM12 2.5V6M10 2.5h4M12 10v3.5l2 1.5M18.5 6.5L20 5" }
    ]

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bar.top
        clip: true
        AlarmsPage { anchors.fill: parent; visible: home.tab === 0; app: home.app }
        TimerPage { anchors.fill: parent; visible: home.tab === 1 }
        StopwatchPage { anchors.fill: parent; visible: home.tab === 2 }
    }

    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(8) + tabRow.height + Theme.u(26) + Theme.bottomInset
        color: Theme.surface1

        Row {
            id: tabRow
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(8)
            spacing: Theme.u(28)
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
                            color: tabItem.current ? Theme.accentInk : Theme.textSecondary
                        }
                    }
                    Label {
                        id: label
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.u(32 + 4)
                        text: tabItem.modelData.title
                        size: 12
                        weight: 600
                        color: tabItem.current ? Theme.textPrimary : Theme.textSecondary
                    }
                    TapHandler { onTapped: home.tab = tabItem.index }
                }
            }
        }
    }
}
