import QtQuick
import Wild.Ui

Page {
    id: page
    property var profile: ({})
    property bool confirming: false
    readonly property bool riseup: profile.uuid === vpn.riseupUuid
    title: profile.name || qsTr("VPN")

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        component Fact: ListRow {
            iconStyle: "none"
            titleWeight: 400
            chevron: false
            interactive: false
        }
        Fact {
            title: qsTr("Kind")
            value: page.profile.kind === "wireguard" ? qsTr("WireGuard") : qsTr("OpenVPN")
        }
        Fact {
            visible: page.riseup
            title: qsTr("Certificate good until")
            value: vpn.certExpires
        }
        Fact {
            title: qsTr("Status")
            value: page.profile.uuid === vpn.activeUuid && vpn.state === "on" ? qsTr("Connected") : qsTr("Not connected")
        }
    }

    Gap { size: 12 }

    Label {
        visible: page.riseup
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Riseup's certificate is renewed by itself a week before it runs out, whenever you connect.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 20 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        style: "destructive"
        text: qsTr("Remove this VPN")
        onClicked: page.confirming = true
    }

    overlay: ConfirmSheet {
        open: page.confirming
        title: qsTr("Remove %1?").arg(page.title)
        body: vpn.alwaysOn && page.profile.uuid === vpn.selected
              ? qsTr("It is your always-on VPN. Without it, apps reach the internet directly.")
              : qsTr("You can add it again later.")
        confirmText: qsTr("Remove")
        onConfirmed: {
            page.confirming = false
            vpn.remove(page.profile.uuid)
            page.pageStack.pop()
        }
        onCancelled: page.confirming = false
    }
}
