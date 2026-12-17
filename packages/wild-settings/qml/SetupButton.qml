import QtQuick
import Wild.Ui
import WildSettings.Backend

// The setup boards' button: 54 high, 14 corners, white with dark ink, or
// plain white text. A light tick of the motor on every press, and the
// board's 97% squeeze.
Item {
    id: btn
    property string text
    property bool primary: true
    property color fill: primary ? "#ffffff" : "transparent"
    property color ink: primary ? "#13161b" : "#ffffff"
    property string iconPaths: ""
    property bool active: true
    signal clicked()

    width: parent ? parent.width : Theme.u(300)
    height: Theme.u(54)
    opacity: active ? 1 : 0.35
    Accessible.role: Accessible.Button
    Accessible.name: text

    Rectangle {
        id: face
        anchors.fill: parent
        radius: Theme.u(14)
        color: btn.fill
        Row {
            anchors.centerIn: parent
            spacing: Theme.u(8)
            SetupIcon {
                visible: btn.iconPaths !== ""
                anchors.verticalCenter: parent.verticalCenter
                paths: btn.iconPaths
                size: 18
                color: btn.ink
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: btn.text
                color: btn.ink
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(16)
                font.weight: Theme.weight(550)
            }
        }
    }
    Spring {
        id: squeeze
        token: Theme.springBounce
        precision: 0.001
        to: tap.pressed && btn.active && !Theme.reducedMotion ? 0.97 : 1
    }
    scale: squeeze.value
    MouseArea {
        id: tap
        anchors.fill: parent
        enabled: btn.active
        onClicked: {
            Fingerprint.haptic("toggle")
            btn.clicked()
        }
    }
}
