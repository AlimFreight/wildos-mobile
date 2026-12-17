import QtQuick
import Wild.Ui
import WildSettings.Backend

// Change the screen lock: the current PIN, password or pattern, then the new
// one twice. Secrets.changePin changes the disk's, then runs passwd, then
// changes the keyring's password over D-Bus, as the shell opens the keyring
// with it (D90). A pattern is its points as digits (PatternPad).
Page {
    id: page

    // pin, password or pattern: what it is now, and what it becomes.
    readonly property string from: shellConf.value("lock/type", "pin")
    property string to: from
    readonly property var names: ({ pin: qsTr("PIN"), password: qsTr("password"), pattern: qsTr("pattern") })
    title: to === from ? (to === "pin" ? qsTr("Change PIN") : to === "password" ? qsTr("Change password") : qsTr("Change pattern"))
                       : to === "pin" ? qsTr("Use a PIN") : to === "password" ? qsTr("Use a password") : qsTr("Use a pattern")

    property int step: 0          // 0 current, 1 new, 2 repeat, 3 done
    property string current: ""
    property string fresh: ""
    property string error: ""
    property bool busy: false

    readonly property string kind: step === 0 ? from : to
    readonly property var prompts: [
        from === "pattern" ? qsTr("Draw your current pattern") : qsTr("Enter your current %1").arg(names[from]),
        to === "pattern" ? qsTr("Draw a new pattern") : qsTr("Choose a new %1").arg(names[to]),
        to === "pattern" ? qsTr("Draw the pattern again") : qsTr("Enter the new %1 again").arg(names[to]),
        to === from ? qsTr("Your %1 is changed").arg(names[to]) : qsTr("The phone now locks with a %1").arg(names[to])]

    function next(v) {
        error = ""
        if (step === 0) {
            current = v
            step = 1
        } else if (step === 1) {
            if (to === "pin" && !/^[0-9]{4,}$/.test(v)) {
                error = qsTr("Use at least 4 digits.")
            } else if (to === "password" && (v.length < 4 || /^[0-9]+$/.test(v))) {
                error = qsTr("Use at least 4 characters, with at least one letter.")
            } else {
                fresh = v
                step = 2
            }
        } else if (step === 2) {
            if (v !== fresh) {
                error = to === "pattern" ? qsTr("The patterns did not match. Draw a new one again.")
                                         : qsTr("They did not match. Choose a new %1 again.").arg(names[to])
                step = 1
            } else {
                busy = true
                Secrets.changePin(current, fresh, to)
            }
        }
        field.text = ""
        pattern.clear()
    }

    Connections {
        target: Secrets
        function onPinChanged(ok, message) {
            page.busy = false
            if (ok) {
                shellConf.setValue("lock/type", page.to)
                // The lock screen's PIN pad confirms by length (behaviour
                // spec, PIN entry), so it needs to know it; never the digits.
                shellConf.setValue("lock/pinLength", page.to === "pin" ? page.fresh.length : 0)
                page.step = 3
                page.error = message
                page.field.input.focus = false
                Qt.inputMethod.hide()
                return
            }
            page.step = 0
            page.error = /manipulation|authentication|incorrect|failure|did not open/i.test(message)
                ? (page.from === "pattern" ? qsTr("That is not your current pattern.")
                   : qsTr("That is not your current %1.").arg(page.names[page.from]))
                : message.length > 0 ? qsTr("Nothing was changed: %1").arg(message)
                : qsTr("Nothing was changed.")
        }
    }
    property alias field: field
    IniFile { id: shellConf; name: "shell" }

    Gap { size: 16 }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: page.prompts[page.step]
        size: 20
        weight: 600
        wrapMode: Text.WordWrap
    }

    Gap { size: 14 }

    TextField {
        id: field
        objectName: "change-pin-field"
        visible: page.step < 3 && page.kind !== "pattern"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: page.kind === "password" ? qsTr("Password") : qsTr("PIN")
        echoMode: TextInput.Password
        inputMethodHints: page.kind === "password"
            ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            : Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
        onAccepted: if (text.length > 0 && !page.busy) page.next(text)
        Component.onCompleted: if (page.kind !== "pattern") input.forceActiveFocus()
    }

    PatternPad {
        id: pattern
        visible: page.step < 3 && page.kind === "pattern"
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - Theme.u(64), Theme.u(282))
        height: width
        busy: page.busy
        dotColour: Theme.textPrimary
        lineColour: Theme.accent
        onSubmitted: (p) => page.next(p)
        onTooShort: page.error = qsTr("Join at least 4 points.")
    }

    Note {
        visible: page.error.length > 0
        text: page.error
        color: Theme.textDestructive
    }

    Gap { size: 20 }

    Button {
        visible: page.step === 3 || page.kind !== "pattern"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: page.step === 3 ? qsTr("Done") : page.step === 2 ? qsTr("Save") : qsTr("Continue")
        busy: page.busy
        enabled: page.step === 3 || (field.text.length > 0 && !page.busy)
        onClicked: page.step === 3 ? page.back() : page.next(field.text)
    }

    Note {
        text: qsTr("It unlocks the phone, its saved passwords and, where the phone encrypts its storage with it, the storage too.")
    }
}
