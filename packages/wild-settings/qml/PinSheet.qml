import QtQuick
import Wild.Ui
import WildSettings.Backend

// Asks for the phone's PIN again before a password is shown. The PIN is
// checked through PAM like the lock screen; a right PIN unlocks passwords
// for a minute (Secrets.unlocked).
Sheet {
    id: sheet
    property string reason: qsTr("Enter your PIN to see this password.")
    property string error: ""
    signal unlocked()
    // The PIN that unlocked, for a caller that has to pass it on (the
    // Settings helper checks it again for Administrator access).
    signal unlockedWith(string pin)
    property string checking: ""

    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    height: Theme.u(340)
    onOpenChanged: {
        error = ""
        pin.text = ""
        if (open) pin.input.forceActiveFocus()
        else pin.input.focus = false
    }
    onClosed: open = false

    Connections {
        target: Secrets
        function onPinChecked(ok) {
            if (!sheet.open) return
            if (ok) {
                const entered = sheet.checking
                sheet.checking = ""
                sheet.open = false
                sheet.unlocked()
                sheet.unlockedWith(entered)
            } else {
                sheet.checking = ""
                sheet.error = qsTr("That PIN is not right.")
                pin.text = ""
            }
        }
    }

    Label {
        width: parent.width
        text: qsTr("Confirm it's you")
        size: 22
        weight: 600
    }
    Label {
        width: parent.width
        text: sheet.error.length > 0 ? sheet.error : sheet.reason
        size: 16
        color: sheet.error.length > 0 ? Theme.textDestructive : Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    TextField {
        id: pin
        objectName: "pin-field"
        // A closed sheet's field must not hold focus, or the keyboard stays up.
        enabled: sheet.open
        width: parent.width
        placeholder: qsTr("PIN")
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        onAccepted: if (text.length > 0) { sheet.checking = text; Secrets.checkPin(text) }
    }
    Button {
        width: parent.width
        text: Secrets.checking ? qsTr("Checking") : qsTr("Continue")
        busy: Secrets.checking
        enabled: pin.text.length > 0 && !Secrets.checking
        onClicked: { sheet.checking = pin.text; Secrets.checkPin(pin.text) }
    }
}
