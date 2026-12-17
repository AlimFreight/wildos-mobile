import QtQuick
import Wild.Ui

// Adding an account: a link (pasted, or handed over by Camera), a setup key
// typed in, or a whole backup from another app.
Page {
    id: page
    title: qsTr("Add an account")
    property string link: ""
    property bool scanHelp: false

    Component.onCompleted: if (link.length > 0) field.text = link

    function add() {
        if (auth.addText(field.text) > 0) {
            page.pageStack.pop()
        }
    }

    Gap { size: 16 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("Paste the code link")
    }

    Gap { size: 10 }

    TextField {
        id: field
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("otpauth://")
        icon: "link"
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
        onAccepted: page.add()
    }

    Gap { size: 10 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        visible: auth.error.length > 0
        text: auth.error
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Gap { size: auth.error.length > 0 ? 10 : 0 }

    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(10)
        Button {
            width: (parent.width - parent.spacing) / 2
            size: "medium"
            style: "secondary"
            text: qsTr("Paste")
            onClicked: field.text = auth.clipboardText()
        }
        Button {
            width: (parent.width - parent.spacing) / 2
            size: "medium"
            text: qsTr("Add")
            enabled: field.text.trim().length > 0
            opacity: enabled ? 1 : 0.5
            onClicked: page.add()
        }
    }

    Gap { size: 24 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            icon: "camera"
            iconStyle: "circle"
            minHeight: 66
            title: qsTr("Scan a QR code")
            subtitle: qsTr("With Camera, then paste it here")
            onClicked: page.scanHelp = !page.scanHelp
        }
        ListRow {
            icon: "key"
            iconStyle: "circle"
            minHeight: 66
            title: qsTr("Enter a setup key")
            subtitle: qsTr("The letters a site shows beside its QR code")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ManualPage.qml"))
        }
        ListRow {
            icon: "download"
            iconStyle: "circle"
            minHeight: 66
            title: qsTr("Bring codes from another app")
            subtitle: qsTr("Aegis, andOTP, 2FAS or Google Authenticator")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ImportPage.qml"))
        }
    }

    Gap { size: 12 }

    Banner {
        visible: page.scanHelp
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "info"
        title: qsTr("Scanning with Camera")
        body: qsTr("Open Camera, choose Scan and point it at the code. Tap Copy, come back here and tap Paste. Google Authenticator's export codes work the same way, one at a time.")
    }
}
