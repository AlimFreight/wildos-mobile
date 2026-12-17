import QtQuick
import Wild.Ui
import WildChat.Backend

// Signing in, one question at a time as TDLib asks: the phone number, the
// code Telegram sends, the cloud password if there is one, and a name for
// a new account. Says up front that this is not Telegram's own app, as
// Telegram's API terms (2.2) require.
Item {
    id: page
    property var app
    property Item pageStack
    readonly property string step: Telegram.authState

    function back() {
        if (step === "code" || step === "password" || step === "registration") Telegram.restartSignIn()
    }

    Rectangle { anchors.fill: parent; color: Theme.bgApp }

    Flickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.u(40)
        Column {
            id: column
            x: Theme.u(22)
            y: Theme.topInset + Theme.u(48)
            width: parent.width - 2 * x
            spacing: Theme.u(14)

            Image {
                width: Theme.u(72)
                height: width
                source: "qrc:/qt/qml/WildChat/icon.svg"
                sourceSize.width: width * 2
                sourceSize.height: height * 2
            }
            Gap { size: 6 }
            Label {
                width: parent.width
                text: page.step === "code" ? qsTr("Enter the code")
                    : page.step === "password" ? qsTr("Your cloud password")
                    : page.step === "registration" ? qsTr("Your name")
                    : page.step === "starting" || page.step === "closing" ? App.name
                    : qsTr("Sign in to Telegram")
                size: 34
                weight: 600
                tracking: -0.015
                wrapMode: Text.WordWrap
                Accessible.role: Accessible.Heading
            }
            Label {
                width: parent.width
                wrapMode: Text.WordWrap
                text: page.step === "phone" ? qsTr("%1 is an unofficial app that uses the Telegram API. Enter your phone number with its country code.").arg(App.name)
                    : page.step === "code" ? Telegram.codeHint
                    : page.step === "password" ? qsTr("Two-step verification is on for this account.") + (Telegram.passwordHint.length > 0 ? " " + qsTr("Hint: %1").arg(Telegram.passwordHint) : "")
                    : page.step === "registration" ? qsTr("This number has no Telegram account yet. Choose the name people will see.")
                    : page.step === "email" ? qsTr("Telegram wants an email address for this account. Set it up in another Telegram app first, then sign in here.")
                    : page.step === "other-device" ? qsTr("Confirm this sign-in from another Telegram app.")
                    : page.step === "closing" ? qsTr("Signing out")
                    : qsTr("Connecting to Telegram")
                size: 17
                color: Theme.textSecondary
            }
            Gap { size: 8 }

            TextField {
                id: phone
                visible: page.step === "phone"
                width: parent.width
                placeholder: qsTr("+44 7700 900123")
                text: "+"
                inputMethodHints: Qt.ImhDialableCharactersOnly
                onAccepted: next.clicked()
            }
            CodeBoxes {
                id: code
                visible: page.step === "code"
                width: parent.width
                length: Telegram.codeLength > 0 ? Telegram.codeLength : 5
                onComplete: Telegram.submitCode(code.text)
            }
            TextField {
                id: password
                visible: page.step === "password"
                width: parent.width
                placeholder: qsTr("Password")
                echoMode: TextInput.Password
                onAccepted: next.clicked()
            }
            TextField {
                id: first
                visible: page.step === "registration"
                width: parent.width
                placeholder: qsTr("First name")
            }
            TextField {
                id: last
                visible: page.step === "registration"
                width: parent.width
                placeholder: qsTr("Last name (optional)")
            }

            Label {
                visible: Telegram.error.length > 0
                width: parent.width
                wrapMode: Text.WordWrap
                text: Telegram.error
                size: 15
                color: Theme.textDestructive
            }

            Button {
                id: next
                visible: ["phone", "code", "password", "registration"].indexOf(page.step) >= 0
                width: parent.width
                text: page.step === "registration" ? qsTr("Create account") : qsTr("Next")
                style: "primary"
                busy: Telegram.busy
                onClicked: {
                    if (page.step === "phone") Telegram.submitPhone(phone.text)
                    else if (page.step === "code") Telegram.submitCode(code.text)
                    else if (page.step === "password") Telegram.submitPassword(password.text)
                    else if (page.step === "registration") Telegram.submitName(first.text, last.text)
                }
            }
            Button {
                visible: page.step === "code"
                width: parent.width
                text: qsTr("Send the code another way")
                style: "secondary"
                size: "medium"
                onClicked: Telegram.resendCode()
            }
            Button {
                visible: ["code", "password", "registration", "email", "other-device"].indexOf(page.step) >= 0
                width: parent.width
                text: qsTr("Use a different number")
                style: "secondary"
                size: "medium"
                onClicked: Telegram.restartSignIn()
            }
            Gap { size: 12 }
            Label {
                visible: page.step === "phone"
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Your number goes to Telegram to sign you in. %1 never uploads your contacts.").arg(App.name)
                size: 13
                color: Theme.textSecondary
            }
        }
    }
}
