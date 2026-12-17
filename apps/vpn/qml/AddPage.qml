import QtQuick
import Wild.Ui

Page {
    id: page
    title: qsTr("Add a VPN")

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            visible: vpn.riseupUuid.length === 0
            icon: "globe"
            minHeight: 66
            title: qsTr("Riseup")
            subtitle: qsTr("Free, no account, run on donations")
            onClicked: page.pageStack.push(Qt.resolvedUrl("RiseupPage.qml"))
        }
        ListRow {
            icon: "download"
            minHeight: 66
            title: qsTr("WireGuard or OpenVPN file")
            subtitle: qsTr("From Mullvad, Proton, IVPN or your own server")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ImportPage.qml"))
        }
    }

    Gap { size: 16 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("A VPN can see every connection this phone makes. Use one you trust as much as your internet provider, or more.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
