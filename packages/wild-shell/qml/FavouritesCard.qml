import QtQuick
import WildShell
import WildShell.Backend

// Small favourites widget (Home board): up to three overlapping avatars,
// "Favourites / Call or text". Tapping opens Contacts.
Card {
    id: card
    property var people: []
    radius: Theme.radiusCard
    height: Theme.u(132)

    // No one starred yet: an empty ring with a plus where the faces go.
    Rectangle {
        visible: card.people.length === 0
        x: Theme.u(16)
        y: Theme.u(14)
        width: Theme.u(46)
        height: width
        radius: width / 2
        color: "transparent"
        border.width: Theme.u(1.5)
        border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.5) : Theme.ink(0.35)
        Glyph {
            anchors.centerIn: parent
            size: Theme.u(18)
            path: "M12 5v14M5 12h14"
        }
    }

    Row {
        x: Theme.u(16)
        y: Theme.u(14)
        spacing: -Theme.u(12)
        Repeater {
            model: card.people.slice(0, 3)
            Rectangle {
                required property var modelData
                width: Theme.u(46)
                height: width
                radius: width / 2
                border.width: Theme.u(2)
                border.color: Qt.rgba(19 / 255, 20 / 255, 23 / 255, 0.9)
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: modelData.from }
                    GradientStop { position: 1; color: modelData.to }
                }
                Text {
                    anchors.centerIn: parent
                    text: modelData.initial
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(16)
                    font.weight: Theme.weight(Font.Bold)
                }
            }
        }
    }

    Column {
        x: Theme.u(16)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(14)
        spacing: Theme.u(1)
        Text {
            text: "Favourites"
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15)
            font.weight: Theme.weight(Font.DemiBold)
        }
        Text {
            text: card.people.length > 0 ? "Call or text" : "Add from Contacts"
            color: Theme.textPrimary
            opacity: 0.78
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(13)
        }
    }
}
