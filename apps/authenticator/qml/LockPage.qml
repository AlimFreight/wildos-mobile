import QtQuick
import Wild.Ui

// The vault is locked: its password, or the phone's PIN through the
// platform keystore when that is turned on.
Page {
    id: page
    headerStyle: "none"

    Component.onCompleted: {
        if (auth.pinUnlockOn) {
            auth.unlockWithPin()
        } else {
            field.input.forceActiveFocus()
        }
    }

    Gap { size: 72 }

    Image {
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(56)
        height: width
        source: Qt.resolvedUrl("../icon.svg")
        sourceSize: Qt.size(width, height)
    }

    Gap { size: 24 }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("Authenticator is locked")
        size: Theme.typeAppTitle
        weight: 600
        Accessible.role: Accessible.Heading
    }

    Gap { size: 10 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Enter your vault password to see your codes.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 28 }

    TextField {
        id: field
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("Password")
        icon: "lock"
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted: auth.unlock(text)
    }

    Gap { size: 12 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: auth.error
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
        text: qsTr("Unlock")
        busy: auth.busy
        onClicked: auth.unlock(field.text)
    }

    Gap { size: 10 }

    Button {
        visible: auth.pinUnlockOn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        text: qsTr("Use phone PIN")
        style: "secondary"
        onClicked: auth.unlockWithPin()
    }
}
