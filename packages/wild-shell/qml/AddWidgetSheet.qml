import QtQuick
import WildShell
import WildShell.Backend

// Add widget, from edit mode: a sheet in the style of the customise pages
// (StyleHome board) listing the home widgets. Favourites and Music always
// show once added, empty or not. Weather and Timer have nothing on the
// phone to feed them yet, so their rows say so and offer no switch: the
// sheet said Remove for widgets that were never on screen.
Item {
    id: sheet
    property bool shown: false
    property bool hasWeather: false
    property bool hasTimer: false

    visible: shown || panel.y < height

    readonly property var widgets: [
        { id: "weather", name: "Weather", about: "Temperature and the day ahead.",
          absent: "Not on this phone yet. There is no weather service.", ready: hasWeather },
        { id: "favourites", name: "Favourites", about: "Call or text the people you star in Contacts.",
          absent: "", ready: true },
        { id: "media", name: "Music", about: "What is playing, with play and pause.",
          absent: "", ready: true },
        { id: "timer", name: "Timer", about: "A running timer at the foot of home.",
          absent: "Not on this phone yet. There is no clock app.", ready: hasTimer }
    ]

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: sheet.shown ? 0.4 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; onClicked: sheet.shown = false }
    }

    Rectangle {
        id: panel
        width: parent.width
        height: column.height + Theme.u(40)
        y: sheet.shown ? parent.height - height + radius : parent.height
        radius: Theme.u(32)
        color: Theme.sheet
        border.color: Theme.sheetEdge
        border.width: 1
        Behavior on y { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtPanel.spring; damping: Motion.qtPanel.damping; epsilon: 0.25 } }

        DragHandler {
            target: null
            xAxis.enabled: false
            property real dy: 0
            onTranslationChanged: if (active) dy = translation.y
            onActiveChanged: if (!active && dy > Theme.u(60)) sheet.shown = false
        }

        Column {
            id: column
            x: Theme.u(20)
            y: Theme.u(10)
            width: parent.width - Theme.u(40)
            spacing: Theme.u(14)

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(44)
                height: Theme.u(5)
                radius: Theme.u(3)
                color: Theme.skeleton
            }
            Text {
                text: "WIDGETS"
                color: Theme.textSecondary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(13)
                font.weight: Theme.weight(Font.DemiBold)
                font.letterSpacing: 0.04 * Theme.u(13)
            }
            Repeater {
                model: sheet.widgets
                Rectangle {
                    required property var modelData
                    readonly property bool added: HomeLayout.widgets.indexOf(modelData.id) >= 0
                    width: column.width
                    height: Theme.u(76)
                    radius: Theme.u(18)
                    color: Theme.sheetRow

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: Theme.u(16)
                        anchors.right: toggle.left
                        anchors.rightMargin: Theme.u(12)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.u(3)
                        Text {
                            text: modelData.name
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(16)
                            font.weight: Theme.weight(Font.DemiBold)
                        }
                        Text {
                            width: parent.width
                            text: modelData.ready ? modelData.about : modelData.absent
                            color: Theme.textSecondary
                            font.family: Theme.fontUi
                            font.weight: Theme.weight(Font.Normal)
                            font.pixelSize: Theme.u(13)
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        id: toggle
                        visible: modelData.ready
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.u(12)
                        anchors.verticalCenter: parent.verticalCenter
                        width: label.implicitWidth + Theme.u(28)
                        height: Theme.u(44)
                        radius: Theme.u(14)
                        color: parent.added ? "transparent" : Theme.textPrimary
                        border.color: Theme.border
                        border.width: parent.added ? 1 : 0
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: parent.parent.added ? "Remove" : "Add"
                            color: parent.parent.added ? Theme.textPrimary : Theme.onPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.u(15)
                            font.weight: Theme.weight(Font.DemiBold)
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                const id = modelData.id
                                const list = HomeLayout.widgets.filter(w => w !== id)
                                if (!toggle.parent.added) list.push(id)
                                HomeLayout.widgets = list
                            }
                        }
                    }
                }
            }
        }
    }
}
