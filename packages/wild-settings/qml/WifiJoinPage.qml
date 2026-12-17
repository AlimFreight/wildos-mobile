import QtQuick
import Wild.Ui
import WildSettings.Backend

// Join a network ("Wi-Fi" board, the join sheet): its password and Join,
// and IP and DNS for setting them before joining. Add network (hidden)
// asks for the network's name and its security too. A network that offers
// WPA3 beside WPA2 can be held to WPA3; an enterprise (802.1X) network
// asks for the account, the sign-in method and how to trust its server.
Page {
    id: page
    property string ssid
    property bool hidden: false
    // open, owe, psk, sae or eap (Network.join); from the access point for a
    // network in range, chosen for Add network.
    property string security: "psk"
    // The network offers WPA3 (SAE) beside WPA2.
    property bool wpa3: false
    property bool wpa3Only: false
    property bool joining: false
    property string eap: "peap"
    // system, none, or a certificate file.
    property string caCert: "system"
    readonly property string name: hidden ? nameField.text.trim() : ssid
    readonly property bool enterprise: security === "eap"
    readonly property bool needsPassword: security === "psk" || security === "sae" || enterprise
    title: hidden ? qsTr("Add network") : ssid

    readonly property var securityLabels: ({
        open: qsTr("None"), psk: qsTr("WPA2 or WPA3 Personal"), sae: qsTr("WPA3 Personal only"),
        eap: qsTr("Enterprise (802.1X)")
    })
    function caLabel(v) {
        if (v === "system") return qsTr("Use the phone's certificates")
        if (v === "none") return qsTr("Don't check")
        return v.split("/").pop()
    }

    readonly property bool complete: {
        if (name.length === 0) return false
        if (security === "psk" || security === "sae") return password.text.length >= 8
        if (enterprise) return identity.text.trim().length > 0 && password.text.length > 0
                             && (caCert === "none" || domain.text.trim().length > 0)
        return true
    }

    function join() {
        page.joining = true
        Network.join(page.name, {
            hidden: page.hidden,
            security: page.security === "psk" && page.wpa3Only ? "sae" : page.security,
            password: page.needsPassword ? password.text : "",
            eap: page.eap,
            identity: identity.text.trim(),
            anonymousIdentity: anonymous.text.trim(),
            caCert: page.caCert,
            domain: domain.text.trim()
        })
    }

    Connections {
        target: Network
        function onConnectFailed(name, message) {
            if (name === page.name) page.joining = false
        }
        function onChanged() {
            if (page.joining && Network.connectedSsid === page.name) page.back()
            if (page.joining && Network.failedSsid === page.name) page.joining = false
        }
    }

    Gap { size: 16 }

    TextField {
        id: nameField
        visible: page.hidden
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        icon: "wifi"
        placeholder: qsTr("Network name")
    }

    Gap { size: 12; visible: page.hidden }

    ListGroup {
        visible: page.hidden || page.wpa3
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            visible: page.hidden
            title: qsTr("Security")
            value: page.securityLabels[page.security] || ""
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("Security"), current: page.security,
                    options: ["open", "psk", "sae", "eap"].map(v => ({ value: v, label: page.securityLabels[v] })) })
                p.picked.connect(v => page.security = v)
            }
        }
        ListRow {
            visible: page.wpa3 && page.security === "psk"
            title: qsTr("WPA3 only")
            subtitle: qsTr("Refuse the older WPA2 handshake on this network")
            minHeight: 66
            chevron: false
            onClicked: page.wpa3Only = !page.wpa3Only
            Switch { checked: page.wpa3Only; onToggled: (c) => page.wpa3Only = c }
        }
    }

    Gap { size: 12; visible: page.hidden || page.wpa3 }

    SegmentedControl {
        visible: page.enterprise
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        options: [["peap", "PEAP"], ["ttls", "TTLS"]]
        current: page.eap
        onPicked: (v) => page.eap = v
    }

    Gap { size: 12; visible: page.enterprise }

    TextField {
        id: identity
        visible: page.enterprise
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        icon: "person"
        placeholder: qsTr("User name")
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
    }

    Gap { size: 12; visible: page.enterprise }

    Rectangle {
        visible: page.needsPassword
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: Theme.u(56)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface2
        border.color: Theme.borderSubtle
        border.width: 1
        // The whole box takes the tap, not only the line of text in it.
        TapHandler {
            onTapped: {
                password.forceActiveFocus()
                Qt.inputMethod.show()
            }
        }
        Icon {
            id: keyIcon
            x: Theme.u(20)
            anchors.verticalCenter: parent.verticalCenter
            name: "key"
            size: 22
        }
        TextInput {
            id: password
            anchors.left: keyIcon.right
            anchors.leftMargin: Theme.u(12)
            anchors.right: show.left
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(17)
            echoMode: show.revealed ? TextInput.Normal : TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            focus: !page.hidden && !page.enterprise
            clip: true
            onAccepted: if (page.complete) page.join()
            TextSelection { input: password }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: password.text.length === 0
                text: qsTr("Password")
                size: 17
                opacity: 0.5
            }
        }
        Item {
            id: show
            property bool revealed: false
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(6)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(44)
            height: width
            Icon {
                anchors.centerIn: parent
                name: "eyeOff"
                size: 20
                opacity: show.revealed ? 1 : 0.6
            }
            MouseArea { anchors.fill: parent; onClicked: show.revealed = !show.revealed }
        }
    }

    Gap { size: 12; visible: page.enterprise }

    ListGroup {
        visible: page.enterprise
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Inner method")
            value: "MSCHAPv2"
            chevron: false
            interactive: false
        }
        ListRow {
            title: qsTr("CA certificate")
            value: page.caLabel(page.caCert)
            onClicked: {
                const files = Network.certificateFiles()
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("CA certificate"), current: page.caCert,
                    note: files.length === 0 ? qsTr("To use a network's own certificate, put its .pem or .crt file in Downloads.") : "",
                    options: [{ value: "system", label: page.caLabel("system"), detail: qsTr("The authorities the phone trusts") }]
                        .concat(files.map(f => ({ value: f, label: page.caLabel(f), detail: f })))
                        .concat([{ value: "none", label: page.caLabel("none"), detail: qsTr("Not safe: anyone nearby could pose as the network") }]) })
                p.picked.connect(v => page.caCert = v)
            }
        }
    }

    Gap { size: 12; visible: page.enterprise && page.caCert !== "none" }

    TextField {
        id: domain
        visible: page.enterprise && page.caCert !== "none"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        icon: "shield"
        placeholder: qsTr("Domain, such as example.ac.uk")
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
    }

    Gap { size: 12; visible: page.enterprise }

    TextField {
        id: anonymous
        visible: page.enterprise
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        icon: "person"
        placeholder: qsTr("Anonymous identity (optional)")
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
    }

    Label {
        visible: page.enterprise
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(8)
        text: page.caCert === "none"
            ? qsTr("The phone will not check that it is talking to the real network, so your password could go to anyone pretending to be it.")
            : qsTr("The network's server must have a certificate for this domain. Your organisation's Wi-Fi instructions name it.")
        size: 13
        color: page.caCert === "none" ? Theme.privacyOn : Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Label {
        visible: (Network.error.length > 0 || Network.failedSsid === page.name) && !page.joining
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: Network.failedSsid === page.name && Network.failedMessage.length > 0 ? Network.failedMessage : qsTr("Couldn't join")
        size: 14
        color: Theme.privacyOn
        wrapMode: Text.WordWrap
    }

    Gap { size: 20 }

    Button {
        id: joinButton
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: qsTr("Join")
        busy: page.joining
        enabled: page.complete
        onClicked: page.join()
    }

    Gap { size: 8 }

    Text {
        visible: !page.hidden
        anchors.horizontalCenter: parent.horizontalCenter
        height: Theme.u(44)
        verticalAlignment: Text.AlignVCenter
        text: qsTr("IP and DNS")
        color: Theme.accentText
        font.family: Theme.fontUi
        font.pixelSize: Theme.fs(15)
        font.weight: Theme.weight(Font.DemiBold)
        TapHandler {
            onTapped: page.pageStack.push(Qt.resolvedUrl("WifiNetworkPage.qml"), { ssid: page.ssid })
        }
    }

    Gap { size: 24 }
}
