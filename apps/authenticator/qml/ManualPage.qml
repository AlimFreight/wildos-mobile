import QtQuick
import Wild.Ui

// A setup key typed in by hand. Most sites use the defaults (time based,
// six digits, every 30 seconds); the rest is there for the few that do not.
Page {
    id: page
    title: qsTr("Enter a setup key")
    property string type: "totp"
    property string algorithm: "SHA1"
    property string digits: "6"
    property bool more: false

    Gap { size: 16 }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(10)

        TextField {
            id: issuer
            width: parent.width
            placeholder: qsTr("Service, such as GitHub")
            onAccepted: account.input.forceActiveFocus()
        }
        TextField {
            id: account
            width: parent.width
            placeholder: qsTr("Account, such as your email")
            inputMethodHints: Qt.ImhNoAutoUppercase
            onAccepted: key.input.forceActiveFocus()
        }
        TextField {
            id: key
            width: parent.width
            placeholder: qsTr("Setup key")
            icon: "key"
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhPreferUppercase
        }
    }

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        ListRow {
            title: qsTr("More options")
            iconStyle: "none"
            titleWeight: 400
            value: page.more ? "" : qsTr("Time based, 6 digits")
            onClicked: page.more = !page.more
        }
    }

    Column {
        visible: page.more
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        topPadding: Theme.u(12)
        spacing: Theme.u(12)

        SegmentedControl {
            width: parent.width
            options: [["totp", qsTr("Time based")], ["hotp", qsTr("Counter")], ["steam", qsTr("Steam")]]
            current: page.type
            onPicked: (v) => page.type = v
        }
        SegmentedControl {
            visible: page.type !== "steam"
            width: parent.width
            options: [["SHA1", "SHA-1"], ["SHA256", "SHA-256"], ["SHA512", "SHA-512"]]
            current: page.algorithm
            onPicked: (v) => page.algorithm = v
        }
        SegmentedControl {
            visible: page.type !== "steam"
            width: parent.width
            options: [["6", qsTr("6 digits")], ["7", qsTr("7 digits")], ["8", qsTr("8 digits")]]
            current: page.digits
            onPicked: (v) => page.digits = v
        }
        TextField {
            id: period
            visible: page.type === "totp"
            width: parent.width
            placeholder: qsTr("Every 30 seconds")
            inputMethodHints: Qt.ImhDigitsOnly
        }
    }

    Gap { size: 12 }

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

    Gap { size: 12 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        text: qsTr("Add account")
        enabled: key.text.trim().length > 0 && (issuer.text.trim().length > 0 || account.text.trim().length > 0)
        opacity: enabled ? 1 : 0.5
        onClicked: {
            const p = parseInt(period.text) || 30
            if (auth.addManual(issuer.text, account.text, key.text, page.type, page.algorithm, parseInt(page.digits), p)) {
                page.pageStack.popTo(page.pageStack.pages[0])
            }
        }
    }
}
