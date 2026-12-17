import QtQuick
import Wild.Ui
import WildSettings.Backend

// One network's details ("Wi-Fi" board): Forget for the network in use or
// Join for another; its IP address and DNS, automatic or set by hand; and
// its private address with the MAC the network sees. Save shows only once
// something has changed, and applies the change at once.
Page {
    id: page
    property string ssid
    title: ssid

    property var info: Network.details(ssid)
    readonly property bool connected: info.connected === true

    // The page's own copy, which Save hands to Network.
    property bool ipManual: info.ipManual === true
    property string address: info.address || info.liveAddress || ""
    property string router: info.router || info.liveRouter || ""
    property string mask: info.mask || info.liveMask || "255.255.255.0"
    property bool dnsManual: info.dnsManual === true
    property var dns: (info.dns && info.dns.length ? info.dns : (info.liveDns || [])).concat([])
    property bool privateMac: info.privateMac !== false
    property bool dirty: false

    function touched() { dirty = true }
    function save() {
        Network.saveDetails(ssid, { ipManual: ipManual, address: address, router: router, mask: mask,
                                    dnsManual: dnsManual, dns: dns, privateMac: privateMac })
        dirty = false
    }
    Connections {
        target: Network
        function onChanged() { if (!page.dirty) page.info = Network.details(page.ssid) }
    }

    overlay: Text {
        visible: page.dirty && info.saved === true
        anchors.right: parent ? parent.right : undefined
        anchors.rightMargin: Theme.u(22)
        y: Theme.topInset + Theme.u(24)
        text: qsTr("Save")
        color: Theme.accentText
        font.family: Theme.fontUi
        font.pixelSize: Theme.fs(17)
        font.weight: Theme.weight(Font.DemiBold)
        TapHandler { onTapped: page.save() }
    }

    component Field: TextField {
        anchors.left: parent ? parent.left : undefined
        anchors.right: parent ? parent.right : undefined
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        inputMethodHints: Qt.ImhPreferNumbers
    }

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            visible: page.connected || info.saved === true
            title: qsTr("Forget")
            titleColor: Theme.textDestructive
            chevron: false
            onClicked: {
                Network.forget(page.ssid)
                page.back()
            }
        }
        ListRow {
            visible: !page.connected
            title: qsTr("Join")
            titleColor: Theme.accentText
            chevron: false
            onClicked: {
                const n = Network.networks.find(x => x.ssid === page.ssid) || {}
                page.pageStack.push(Qt.resolvedUrl("WifiJoinPage.qml"), { ssid: page.ssid, security: n.security || "psk", wpa3: !!n.wpa3 })
            }
        }
    }

    SectionHeader { x: Theme.u(22); topPadding: Theme.u(20); bottomPadding: Theme.u(8); text: qsTr("IP address") }
    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        segmentHeight: 36
        options: [["auto", qsTr("Automatic")], ["manual", qsTr("Manual")]]
        current: page.ipManual ? "manual" : "auto"
        onPicked: (v) => { page.ipManual = v === "manual"; page.touched() }
    }
    Gap { size: 10 }
    ListGroup {
        visible: !page.ipManual && page.connected
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow { title: qsTr("IP address"); value: info.liveAddress || ""; chevron: false; interactive: false }
        ListRow { title: qsTr("Router"); value: info.liveRouter || ""; chevron: false; interactive: false; showDivider: true }
        ListRow { title: qsTr("Subnet mask"); value: info.liveMask || ""; chevron: false; interactive: false; showDivider: true }
        ListRow { visible: (info.ipv6 || "") !== ""; title: qsTr("IPv6"); value: info.ipv6 || ""; chevron: false; interactive: false; showDivider: true }
    }
    Column {
        visible: page.ipManual
        width: parent.width
        spacing: Theme.u(10)
        Field { placeholder: qsTr("IP address"); text: page.address; onTextChanged: if (text !== page.address) { page.address = text; page.touched() } }
        Field { placeholder: qsTr("Router"); text: page.router; onTextChanged: if (text !== page.router) { page.router = text; page.touched() } }
        Field { placeholder: qsTr("Subnet mask"); text: page.mask; onTextChanged: if (text !== page.mask) { page.mask = text; page.touched() } }
    }

    SectionHeader { x: Theme.u(22); topPadding: Theme.u(20); bottomPadding: Theme.u(8); text: qsTr("DNS") }
    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        segmentHeight: 36
        options: [["auto", qsTr("Automatic")], ["manual", qsTr("Manual")]]
        current: page.dnsManual ? "manual" : "auto"
        onPicked: (v) => {
            page.dnsManual = v === "manual"
            if (page.dnsManual && page.dns.length === 0) page.dns = ["", ""]
            page.touched()
        }
    }
    Gap { size: 10 }
    ListGroup {
        visible: !page.dnsManual && page.connected && (info.liveDns || []).length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: info.liveDns || []
            ListRow { required property string modelData; required property int index
                      title: qsTr("Server"); value: modelData; chevron: false; interactive: false; showDivider: index > 0 }
        }
    }
    Column {
        visible: page.dnsManual
        width: parent.width
        spacing: Theme.u(10)
        Repeater {
            model: page.dns.length
            Field {
                required property int index
                placeholder: qsTr("Server %1").arg(index + 1)
                text: page.dns[index] || ""
                onTextChanged: if (text !== page.dns[index]) {
                    const d = page.dns.slice()
                    d[index] = text
                    page.dns = d
                    page.touched()
                }
            }
        }
        Text {
            x: Theme.u(22)
            height: Theme.u(40)
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Add server")
            color: Theme.accentText
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(15)
            font.weight: Theme.weight(Font.DemiBold)
            TapHandler { onTapped: page.dns = page.dns.concat([""]) }
        }
    }

    SectionHeader { x: Theme.u(22); topPadding: Theme.u(20); bottomPadding: Theme.u(8); text: qsTr("Privacy") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Private address")
            subtitle: page.privateMac && (info.mac || "") !== "" && !info.macPrivate
                      ? qsTr("This phone's Wi-Fi can't change its address yet, so networks see its own") : ""
            chevron: false
            interactive: false
            Switch {
                checked: page.privateMac
                onToggled: (on) => { page.privateMac = on; page.touched() }
            }
        }
        ListRow { visible: (info.mac || "") !== ""; title: qsTr("MAC"); value: info.mac || ""; chevron: false; interactive: false; showDivider: true }
    }

    Gap { size: 24 }
}
