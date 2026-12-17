import QtQuick
import Wild.Ui

// A session in the Session board's top row: its mark and name in the
// terminal face, on a filled tile while it is the one shown.
Rectangle {
    id: tab
    property string name
    property color mark
    property bool current: false
    signal clicked()

    height: Theme.u(36)
    width: content.implicitWidth + Theme.u(24)
    radius: Theme.u(10)
    color: current ? TermColours.barTile : "transparent"
    Behavior on color { ColorAnimation { duration: Theme.ms(200) } }
    Accessible.role: Accessible.PageTab
    Accessible.name: name

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Theme.u(7)
        Diamond {
            anchors.verticalCenter: parent.verticalCenter
            size: Theme.u(7)
            color: tab.mark
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: tab.name
            size: 13
            weight: 500
            font.family: Prefs.mono
            color: tab.current ? TermColours.barInk : TermColours.barSoft(0.55)
        }
    }
    Pressable {
        anchors.fill: parent
        radius: parent.radius
        onClicked: tab.clicked()
    }
}
