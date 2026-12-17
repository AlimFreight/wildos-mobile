import QtQuick

// Pill buttons.
//   style   "primary"     the accent, on-accent text (Continue, Done)
//           "secondary"   8% white, no border (Cancel)
//           "destructive" 8% white, #ff8f87 text
//           "light"       white with #141618 text
//   size    "large" 56 high, 17 point (Continue)
//           "medium" 48 high, 16 point
//           "small" 40 high, 15 point (Cancel, Done)
// Buttons say what happens: "Keep blocked", never "OK".
Item {
    id: button
    property string text
    property string icon
    property string style: "primary"
    property string size: "large"
    property bool busy: false
    signal clicked()

    // Board v3: rounded rectangles, 22 large, 14 medium, 16 small.
    // A rounded square by its height, never a pill (Theme.shapeRadius).
    property real cornerRadius: Theme.u(Theme.shapeRadius(h))
    readonly property real h: size === "large" ? 56 : size === "medium" ? 48 : 40
    // "light" is the neutral high-emphasis button: white on a dark theme,
    // ink on a light one, where white would vanish into the card.
    readonly property color fg: style === "primary" ? Theme.accentInk
                               : style === "light" ? (Theme.dark ? Theme.textOnLight : "#ffffff")
                               : style === "destructive" ? Theme.textDestructive : Theme.textPrimary

    implicitHeight: Theme.u(h)
    implicitWidth: content.implicitWidth + Theme.u(size === "small" ? (style === "primary" ? 40 : 32) : 48)
    opacity: enabled ? (busy ? 0.7 : 1) : 0.4
    Accessible.role: Accessible.Button
    Accessible.name: text

    AccentFill {
        anchors.fill: parent
        visible: button.style === "primary"
        radius: button.cornerRadius
    }
    Rectangle {
        anchors.fill: parent
        visible: button.style !== "primary"
        radius: button.cornerRadius
        color: button.style === "light" ? Theme.textPrimary : Theme.controlFill
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Theme.u(8)
        Icon {
            visible: button.icon.length > 0
            anchors.verticalCenter: parent.verticalCenter
            name: button.icon
            size: 20
            color: button.fg
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            size: button.size === "large" ? 17 : button.size === "medium" ? 16 : 15
            weight: button.style === "primary" ? 700 : 600
            color: button.fg
        }
    }

    Pressable {
        scaleTarget: button
        anchors.fill: parent
        radius: button.cornerRadius
        washOpacity: button.style === "primary" || button.style === "light" ? 0.18 : 0.06
        enabled: !button.busy
        onClicked: button.clicked()
    }
}
