import QtQuick
import Wild.Ui

// One big control, what it is connected through, and always-on with the
// kill switch, in the Privacy board's rows.
Page {
    id: page
    title: qsTr("VPN")
    headerStyle: "large"

    readonly property var current: {
        for (const p of vpn.profiles) if (p.uuid === vpn.selected) return p
        return null
    }
    readonly property var active: {
        for (const p of vpn.profiles) if (p.uuid === vpn.activeUuid) return p
        return null
    }
    readonly property bool riseup: current !== null && current.uuid === vpn.riseupUuid
    function placeOf(p) {
        return p && p.uuid === vpn.riseupUuid ? vpn.locationName : ""
    }

    backdrop: RoundButton {
        x: parent.width - width - Theme.u(Theme.pageMargin)
        y: Theme.topInset + Theme.u(28)
        icon: "plus"
        visible: vpn.supported
        Accessible.name: qsTr("Add a VPN")
        onClicked: page.pageStack.push(Qt.resolvedUrl("AddPage.qml"))
    }

    Gap { size: 12 }

    Banner {
        visible: !vpn.checking && !vpn.supported
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "attention"
        title: qsTr("This Wild OS cannot run VPNs for apps yet")
        body: qsTr("VPN needs the phone's VPN service, which comes with the next platform update. Nothing has been changed on this phone.")
    }

    Gap { size: 36 }

    ConnectButton {
        anchors.horizontalCenter: parent.horizontalCenter
        status: vpn.state
        busy: vpn.busy
        enabled: vpn.supported
        opacity: vpn.supported ? 1 : 0.4
        onClicked: vpn.toggle()
    }

    Gap { size: 28 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        size: Theme.typeAppTitle
        weight: 600
        text: vpn.state === "on" ? qsTr("Connected")
            : vpn.state === "connecting" || (vpn.busy && vpn.state === "off") ? qsTr("Connecting")
            : vpn.state === "disconnecting" ? qsTr("Disconnecting")
            : qsTr("Not connected")
        Accessible.role: Accessible.Heading
    }

    Gap { size: 6 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
        text: {
            if (vpn.state === "on" && page.active) {
                const place = page.placeOf(page.active)
                return place.length > 0 ? qsTr("Through %1, %2").arg(page.active.name).arg(place)
                                        : qsTr("Through %1").arg(page.active.name)
            }
            if (vpn.profiles.length === 0) return qsTr("Tap to connect with Riseup, free and with no account.")
            if (vpn.lockdown) return qsTr("Apps cannot reach the internet until the VPN connects.")
            return qsTr("Apps reach the internet directly.")
        }
    }

    Gap { size: 12 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        visible: vpn.error.length > 0
        horizontalAlignment: Text.AlignHCenter
        text: vpn.error
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Gap { size: 24 }

    ListGroup {
        visible: vpn.profiles.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "globe"
            minHeight: 66
            title: page.current ? page.current.name : ""
            subtitle: page.riseup ? qsTr("Location: %1").arg(vpn.locationName)
                                  : page.current ? (page.current.kind === "wireguard" ? qsTr("WireGuard") : qsTr("OpenVPN")) : ""
            onClicked: page.pageStack.push(Qt.resolvedUrl("LocationsPage.qml"))
        }
    }

    Gap { size: 20 }

    SectionHeader {
        visible: vpn.profiles.length > 0
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Protection")
    }
    Gap { size: 10 }
    ListGroup {
        visible: vpn.profiles.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "restart"
            minHeight: 66
            title: qsTr("Always-on VPN")
            subtitle: qsTr("Connects by itself, on every network")
            chevron: false
            onClicked: vpn.setAlwaysOn(!vpn.alwaysOn, vpn.lockdown)
            Switch {
                checked: vpn.alwaysOn
                busy: vpn.busy
                onToggled: (on) => vpn.setAlwaysOn(on, vpn.lockdown)
            }
        }
        ListRow {
            icon: "firewall"
            minHeight: 66
            title: qsTr("Block connections without VPN")
            subtitle: vpn.alwaysOn ? qsTr("Nothing leaves the phone while the tunnel is down")
                                   : qsTr("Turn on Always-on VPN first")
            chevron: false
            interactive: vpn.alwaysOn
            opacity: vpn.alwaysOn ? 1 : 0.5
            onClicked: vpn.setAlwaysOn(true, !vpn.lockdown)
            Switch {
                checked: vpn.lockdown
                busy: vpn.busy
                onToggled: (on) => { if (vpn.alwaysOn) vpn.setAlwaysOn(true, on) }
            }
        }
    }
}
