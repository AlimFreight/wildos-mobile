import QtQuick
import Wild.Ui

// First run: the password that locks the vault. Laid out like the Unlock
// board: the app's mark, a 26 point title and one plain sentence above the
// fields.
Page {
    id: page
    headerStyle: "none"

    Gap { size: 56 }

    Image {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(56)
        height: width
        source: Qt.resolvedUrl("../icon.svg")
        sourceSize: Qt.size(width, height)
    }

    Gap { size: 24 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Lock your codes")
        size: Theme.typeAppTitle
        weight: 600
        wrapMode: Text.WordWrap
        Accessible.role: Accessible.Heading
    }

    Gap { size: 10 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Your sign-in codes are kept encrypted with a password. Choose one you will remember: if it is lost, so are the codes, unless you have a backup.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 28 }

    TextField {
        id: first
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("Password")
        icon: "key"
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted: second.input.forceActiveFocus()
    }

    Gap { size: 10 }

    TextField {
        id: second
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("The same password again")
        icon: "key"
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted: page.go()
    }

    Gap { size: 12 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: page.problem.length > 0 ? page.problem : auth.error
        visible: text.length > 0
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Gap { size: 12 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        text: qsTr("Create vault")
        busy: auth.busy
        onClicked: page.go()
    }

    Gap { size: 16 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Coming from Aegis, andOTP, 2FAS or Google Authenticator? You can bring your codes over next.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    property string problem: ""
    function go() {
        if (first.text.length < 8) {
            problem = qsTr("Use at least 8 characters.")
        } else if (first.text !== second.text) {
            problem = qsTr("The two passwords are not the same.")
        } else {
            problem = ""
            auth.create(first.text)
        }
    }
}
