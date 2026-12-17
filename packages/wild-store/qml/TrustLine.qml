import QtQuick
import Wild.Ui
import WildStore

// A small trust mark under an app's name: the filled shield and a label in
// the protection blue ("Tested on Wild OS", "Verified developer"). kind
// "warning" is for "May not fit your screen", in amber with no shield.
Row {
    id: line
    property string text
    property string kind: "trust"
    property real textSize: 12
    property real markSize: 13

    spacing: Theme.u(5)
    visible: text.length > 0

    ShieldMark {
        anchors.verticalCenter: parent.verticalCenter
        visible: line.kind === "trust"
        size: line.markSize
    }
    Icon {
        anchors.verticalCenter: parent.verticalCenter
        visible: line.kind === "warning"
        name: "warning"
        size: line.markSize
        color: Theme.privacyOn
    }
    Label {
        anchors.verticalCenter: parent.verticalCenter
        text: line.text
        size: line.textSize
        weight: 600
        color: line.kind === "trust" ? Theme.textTrust : Theme.privacyOn
    }
}
