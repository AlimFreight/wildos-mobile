import QtQuick
import Wild.Ui

// Which VPN, and for Riseup which place. Changing either while connected
// moves the tunnel at once.
Page {
    id: page
    title: qsTr("Location")

    component Check: Icon {
        name: "check"
        size: 22
        color: Theme.accent
    }

    Gap { size: 16 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Your VPNs")
    }
    Gap { size: 10 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: vpn.profiles
            ListRow {
                required property var modelData
                icon: modelData.uuid === vpn.riseupUuid ? "globe" : "key"
                minHeight: 66
                title: modelData.name
                subtitle: modelData.uuid === vpn.riseupUuid ? qsTr("Riseup, free")
                        : modelData.kind === "wireguard" ? qsTr("WireGuard") : qsTr("OpenVPN")
                chevron: false
                onClicked: vpn.selected = modelData.uuid
                Check { visible: modelData.uuid === vpn.selected }
                RoundButton {
                    icon: "info"
                    size: 40
                    iconSize: 20
                    Accessible.name: qsTr("About %1").arg(modelData.name)
                    onClicked: page.pageStack.push(Qt.resolvedUrl("ProfilePage.qml"), { profile: modelData })
                }
            }
        }
    }

    Gap { size: 20 }

    SectionHeader {
        visible: vpn.selected === vpn.riseupUuid && vpn.locations.length > 0
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Riseup locations")
    }
    Gap { size: 10 }
    ListGroup {
        visible: vpn.selected === vpn.riseupUuid && vpn.locations.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "arrow"
            minHeight: 66
            title: qsTr("Fastest")
            subtitle: qsTr("The nearest servers, chosen by Riseup")
            chevron: false
            onClicked: vpn.setLocation("auto")
            Check { visible: vpn.location === "auto" }
        }
        Repeater {
            model: vpn.locations
            ListRow {
                required property var modelData
                icon: "location"
                minHeight: 66
                title: modelData.name
                subtitle: qsTr("%n servers", "", modelData.gateways)
                chevron: false
                onClicked: vpn.setLocation(modelData.key)
                Check { visible: vpn.location === modelData.key }
            }
        }
    }

    Gap { size: 20 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        style: "secondary"
        text: qsTr("Add a VPN")
        onClicked: page.pageStack.push(Qt.resolvedUrl("AddPage.qml"))
    }
}
