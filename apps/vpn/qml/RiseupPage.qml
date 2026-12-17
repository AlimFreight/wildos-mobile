import QtQuick
import Wild.Ui

// What Riseup is, in its own words where it has them, before connecting.
Page {
    id: page
    title: qsTr("Riseup")

    Connections {
        target: vpn
        function onImported(uuid, name) { page.pageStack.popTo(page.pageStack.pages[0]) }
    }

    Gap { size: 16 }

    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "protected"
        title: qsTr("No account, no IP address logs")
        body: qsTr("Riseup says: \"Unlike most other VPN providers, Riseup does not log your IP address.\"")
    }

    Gap { size: 16 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Riseup is a non-profit collective in Seattle. Its VPN is free and \"entirely funded through donations from users\"; it costs Riseup about 60 US dollars a year for each person who uses it.\n\nThe phone asks Riseup for its list of servers and for a certificate that lets it connect; nothing about you is sent. Riseup's servers are in Paris, Amsterdam, Montreal and Miami.\n\nBy using it you agree to Riseup's terms (riseup.net/tos): no harassment, threats or spam, and no attempts to break into computers.")
        size: 15
        color: Theme.textCardBody
        wrapMode: Text.WordWrap
    }

    Gap { size: 16 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        visible: vpn.error.length > 0
        text: vpn.error
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Gap { size: 12 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        text: qsTr("Connect with Riseup")
        busy: vpn.busy
        onClicked: vpn.addRiseup()
    }

    Gap { size: 10 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        style: "secondary"
        text: qsTr("Donate to Riseup")
        onClicked: vpn.openDonate()
    }

    Gap { size: 16 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Wild OS VPN connects to Riseup with code from Riseup's own app, Bitmask. It is not made by Riseup.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
