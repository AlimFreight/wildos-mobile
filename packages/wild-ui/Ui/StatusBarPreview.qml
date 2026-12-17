import QtQuick

// The boards' status row (time, Wi-Fi, battery). Only for preview windows
// run outside wild-shell, where the shell's own status bar is missing; it
// shows fixed sample values and must never appear on a phone.
Item {
    width: parent ? parent.width : Theme.u(390)
    height: Theme.u(Theme.statusBar)

    Label {
        x: Theme.u(30)
        y: Theme.u(16)
        text: "09:41"
        size: 15
        weight: 600
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(30)
        y: Theme.u(16)
        spacing: Theme.u(8)
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: "wifi"
            size: 18
            }
        BatteryIcon {
            anchors.verticalCenter: parent.verticalCenter
            level: 82
        }
    }
}
