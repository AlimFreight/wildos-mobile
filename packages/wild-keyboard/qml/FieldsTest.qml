import QtQuick
import QtQuick.Window
import Wild.Ui

// wild-keyboard --fields: an ordinary app window with one field of each
// kind an app can ask for, for tests/emu/keyboard.py and for trying the
// keyboard by hand. It types through the session's input context like any
// Qt app.
Window {
    id: window
    width: 440
    height: 800
    visible: true
    color: Theme.bgApp
    title: "Keyboard fields"

    readonly property var fields: [
        { name: "digits", label: "Digits", hints: Qt.ImhDigitsOnly, secret: false },
        { name: "pin", label: "PIN", hints: Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText, secret: true },
        { name: "password", label: "Password", hints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText, secret: true },
        { name: "email", label: "Email", hints: Qt.ImhEmailCharactersOnly, secret: false },
        { name: "url", label: "Web address", hints: Qt.ImhUrlCharactersOnly, secret: false },
        { name: "phone", label: "Phone", hints: Qt.ImhDialableCharactersOnly, secret: false },
        { name: "number", label: "Amount", hints: Qt.ImhFormattedNumbersOnly, secret: false },
        { name: "text", label: "Message", hints: Qt.ImhNone, secret: false }
    ]

    Component.onCompleted: Theme.screenWidth = width

    Column {
        x: Theme.u(16)
        y: Theme.u(40)
        width: parent.width - 2 * x
        spacing: Theme.u(8)
        Repeater {
            model: window.fields
            Rectangle {
                width: parent.width
                height: Theme.u(52)
                radius: Theme.u(14)
                color: Theme.surface1
                border.color: input.activeFocus ? Theme.selection : Theme.border
                Text {
                    x: Theme.u(14)
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(110)
                    text: modelData.label
                    color: Theme.textSecondary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                }
                TextInput {
                    id: input
                    objectName: modelData.name
                    x: Theme.u(130)
                    width: parent.width - x - Theme.u(14)
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(17)
                    clip: true
                    inputMethodHints: modelData.hints
                    echoMode: modelData.secret ? TextInput.Password : TextInput.Normal
                }
            }
        }
    }
}
