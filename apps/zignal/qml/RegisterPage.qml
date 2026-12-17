import QtQuick
import Wild.Ui
import Zignal

// Making this phone the main Signal device for a number: the number, then
// Signal's check that a person is asking, then the code Signal texts.
Page {
    id: page
    property var app
    title: qsTr("Your number")
    headerStyle: "title"

    // number, check, waiting, code
    property string step: "number"
    readonly property string captchaUrl: Signal.staging
        ? "https://signalcaptchas.org/staging/registration/generate.html"
        : "https://signalcaptchas.org/registration/generate.html"
    readonly property bool numberOk: /^\+[1-9][0-9 ]{6,17}$/.test(number.text.trim())
    readonly property bool tokenOk: token.text.trim().indexOf("signalcaptcha://") === 0
        || /^signal-hcaptcha\./.test(token.text.trim())

    onBack: {
        // Leaving part way through: forget it and start clean.
        if (step !== "number") Signal.restart()
    }

    Connections {
        target: Signal
        function onStateChanged() {
            if (Signal.state === "code") page.step = "code"
            else if (Signal.state === "setup" && page.step !== "number") page.step = "check"
        }
    }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        size: 15
        color: Theme.textSecondary
        text: page.step === "number"
            ? qsTr("Enter the number with its country code. Signal sends it a text with a code. If this number already uses Signal on another phone, that phone stops receiving messages.")
            : page.step === "code"
            ? qsTr("Enter the six digit code Signal sent to %1.").arg(number.text.trim())
            : qsTr("Signal needs a quick check that a person is asking. Open it, solve it, then copy the link the finished check gives you and paste it here.")
    }
    Gap { size: 20 }

    TextField {
        id: number
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: page.step === "number"
        placeholder: qsTr("+44 7700 900123")
        icon: "phone"
        inputMethodHints: Qt.ImhDialableCharactersOnly
        text: "+"
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(12)
        visible: page.step === "check" || page.step === "waiting"

        Button {
            width: parent.width
            style: "secondary"
            icon: "open"
            text: qsTr("Open the check")
            onClicked: Shell.openUrl(page.captchaUrl)
        }
        // The address, for when this phone has no browser to open it in.
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: page.captchaUrl.replace("https://", "")
            size: 13
            color: Theme.textSecondary
            elide: Text.ElideMiddle
        }
        TextField {
            id: token
            width: parent.width
            placeholder: qsTr("signalcaptcha://")
            icon: "key"
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        }
        Button {
            width: parent.width
            style: "secondary"
            size: "medium"
            text: qsTr("Paste from clipboard")
            onClicked: token.text = Shell.readClipboard().trim()
        }
    }

    TextField {
        id: code
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: page.step === "code"
        placeholder: qsTr("123 456")
        icon: "lock"
        inputMethodHints: Qt.ImhDigitsOnly
    }

    Gap { size: 24 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        busy: page.step === "waiting" || (page.step === "code" && Signal.state !== "code")
        enabled: page.step === "number" ? page.numberOk
               : page.step === "check" ? page.tokenOk
               : page.step === "code" ? code.text.replace(/[^0-9]/g, "").length === 6
               : false
        text: page.step === "code" ? qsTr("Confirm") : page.step === "number" ? qsTr("Continue") : qsTr("Send me a code")
        onClicked: {
            if (page.step === "number") {
                page.step = "check"
            } else if (page.step === "check") {
                Signal.clearError()
                page.step = "waiting"
                Signal.command({ op: "register", phone: number.text.replace(/ /g, ""), captcha: token.text.trim() })
            } else if (page.step === "code") {
                Signal.command({ op: "code", code: code.text })
            }
        }
    }

    Gap { size: 16 }
    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: Signal.lastError.text !== undefined
        tone: "attention"
        title: Signal.lastError.kind === "rate-limit" ? qsTr("Signal asked us to slow down")
             : Signal.lastError.kind === "no-internet" ? qsTr("No connection to Signal")
             : page.step === "code" ? qsTr("That code did not work") : qsTr("Signal did not accept that")
        body: Signal.lastError.kind === "rate-limit" ? qsTr("Wait a while before trying again.")
            : qsTr("Check the number, solve a new check and try again.")
    }

    // Said before anything is sent: Zignal cannot set a Signal PIN yet.
    Gap { size: 16 }
    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: page.step !== "code"
        tone: "attention"
        title: qsTr("No registration lock")
        body: qsTr("%1 cannot set a Signal PIN yet, so this number will have no registration lock. Anyone who gets its texts, for example by taking over the SIM, could register it on another phone. Your past messages stay private, but they would receive new ones until you register again.").arg(Branding.appName)
    }

    Gap { size: 16 }
    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        visible: page.step === "number"
        wrapMode: Text.WordWrap
        size: 13
        color: Theme.textSecondary
        text: qsTr("Signal's terms apply to your account: signal.org/legal. %1 is an independent app.").arg(Branding.appName)
    }
}
