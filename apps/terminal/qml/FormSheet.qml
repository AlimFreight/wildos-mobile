import QtQuick
import Wild.Ui

// A short form in a sheet: one or two fields, an optional switch and the
// button that does it (Connect, Save host, Save snippet).
Item {
    id: form
    property bool open: false
    property string title
    property string body
    property string firstLabel
    property string secondLabel
    property bool secondShown: secondLabel.length > 0
    property bool firstMono: false
    property bool secondMono: false
    property string switchLabel
    property bool switchOn: false
    property string actionText
    property alias first: firstField.text
    property alias second: secondField.text
    signal done()

    function show() {
        firstField.text = ""
        secondField.text = ""
        open = true
        firstField.input.forceActiveFocus()
    }

    anchors.fill: parent
    visible: open || scrim.opacity > 0
    z: 50

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "black"
        opacity: form.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea {
            anchors.fill: parent
            enabled: form.open
            onClicked: form.open = false
        }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: content.implicitHeight + Theme.u(10 + 5 + 16) + Theme.u(28) + Theme.bottomInset
        open: form.open
        onClosed: form.open = false

        Column {
            id: content
            width: parent.width
            spacing: Theme.u(12)
            Label {
                width: parent.width
                text: form.title
                size: 20
                weight: 600
            }
            Label {
                width: parent.width
                visible: form.body.length > 0
                text: form.body
                size: 15
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            TextField {
                id: firstField
                width: parent.width
                placeholder: form.firstLabel
                input.font.family: form.firstMono ? Prefs.mono : Theme.fontUi
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
                onAccepted: if (!form.secondShown) form.done()
            }
            TextField {
                id: secondField
                width: parent.width
                visible: form.secondShown
                placeholder: form.secondLabel
                input.font.family: form.secondMono ? Prefs.mono : Theme.fontUi
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onAccepted: form.done()
            }
            Item {
                width: parent.width
                height: Theme.u(44)
                visible: form.switchLabel.length > 0
                Label {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: form.switchLabel
                    size: 15
                }
                Switch {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: form.switchOn
                    onToggled: (on) => form.switchOn = on
                }
            }
            Button {
                width: parent.width
                text: form.actionText
                onClicked: form.done()
            }
        }
    }
}
