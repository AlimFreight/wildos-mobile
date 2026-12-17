import QtQuick
import Wild.Ui
import WildPhone.Backend

// The dialer from Proto.dc.html: number, a hint, the keypad and the green
// call button. Without a modem the hint says so and the call button rests.
Item {
    id: page
    property Item pageStack
    property string number
    // The emergency dialer (wild-phone --emergency, the power menu's
    // Emergency, also over the lock screen): it calls emergency numbers only.
    property bool emergency: false
    signal cancelled()
    // 112 works on every GSM phone and is routed to the local service
    // wherever the phone is; the rest are national numbers.
    readonly property var emergencyNumbers: ["112", "999", "911", "000", "08", "110", "118", "119", "100", "101", "102",
                                             "103", "108", "111", "117", "120", "122", "190", "192", "193", "197"]
    // The owner's emergency contacts and medical details (Launcher.emergencyInfo).
    property var info: ({})
    readonly property var contactNumbers: (info.contacts || []).map(c => c.number.replace(/[^0-9+]/g, ""))
    readonly property bool isEmergencyNumber: emergencyNumbers.indexOf(number) >= 0
                                              || contactNumbers.indexOf(number.replace(/[^0-9+]/g, "")) >= 0

    readonly property real boardTop: Theme.topInset - Theme.u(Theme.statusBar)
    readonly property bool canCall: (Modem.ready || Platform.demo) && number.length > 0 && (!emergency || isEmergencyNumber)

    focus: true
    Keys.onPressed: (e) => {
        if (/^[0-9*#+]$/.test(e.text)) { page.add(e.text); e.accepted = true }
        else if (e.key === Qt.Key_Backspace) { page.number = page.number.slice(0, -1); e.accepted = true }
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { page.call(); e.accepted = true }
    }

    function add(k) { number = (number + k).slice(0, 20) }
    function call() { if (canCall) Calls.dial(number) }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        visible: page.emergency
        x: Theme.u(16)
        y: page.boardTop + Theme.u(54)
        width: parent.width - 2 * x
        height: Theme.u(44)
        RoundButton {
            icon: "close"
            iconSize: 18
            onClicked: page.cancelled()
            Accessible.name: qsTr("Cancel")
        }
        Label {
            anchors.centerIn: parent
            text: qsTr("Emergency call")
            size: 17
            weight: 600
            color: Theme.textDestructive
        }
        RoundButton {
            anchors.right: parent.right
            visible: !!page.info.contacts
            icon: "info"
            iconSize: 20
            onClicked: infoPage.open = true
            Accessible.name: qsTr("Emergency information")
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: page.boardTop + Theme.u(110)
        width: parent.width

        Label {
            width: parent.width
            height: Theme.u(54)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: page.number.length > 0 ? page.number : " "
            size: page.number.length > 13 ? 28 : 36
            weight: 300
            tracking: 0.02
            font.features: { "tnum": 1 }
            elide: Text.ElideLeft
        }
        Label {
            width: parent.width
            height: Theme.u(24)
            horizontalAlignment: Text.AlignHCenter
            text: !Modem.ready && !Platform.demo ? Modem.status
                : page.emergency && page.number.length > 0 && !page.isEmergencyNumber ? qsTr("Only emergency numbers and your emergency contacts")
                : page.emergency ? qsTr("Tap the green button to call emergency services")
                : page.number.length > 0 ? qsTr("Tap the green button to call") : qsTr("Enter a number")
            size: 14
            color: Theme.textSecondary
        }
        Item { width: 1; height: Theme.u(24) }

        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 3
            rowSpacing: Theme.u(16)
            columnSpacing: Theme.u(20)
            Repeater {
                model: [["1", ""], ["2", "ABC"], ["3", "DEF"], ["4", "GHI"], ["5", "JKL"], ["6", "MNO"],
                        ["7", "PQRS"], ["8", "TUV"], ["9", "WXYZ"], ["*", ""], ["0", "+"], ["#", ""]]
                delegate: DialKey {
                    required property var modelData
                    digit: modelData[0]
                    letters: modelData[1]
                    onPressed: { Platform.playKeyTone(digit); page.add(digit) }
                    onHeld: if (digit === "0") page.add("+")
                }
            }
        }

        Item { width: 1; height: Theme.u(22) }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.u(48)
            Item { width: Theme.u(44); height: Theme.u(80) }
            Rectangle {
                width: Theme.u(80)
                height: width
                radius: Theme.cornerFor(width)
                color: "#2fbf71"
                opacity: page.canCall ? 1 : 0.4
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Call")
                Icon {
                    anchors.centerIn: parent
                    path: "M22 16.9v3a2 2 0 0 1-2.2 2 19.8 19.8 0 0 1-8.6-3.1 19.5 19.5 0 0 1-6-6A19.8 19.8 0 0 1 2.1 4.2 2 2 0 0 1 4.1 2h3a2 2 0 0 1 2 1.7c.1 1 .4 1.9.7 2.8a2 2 0 0 1-.5 2.1L8 9.9a16 16 0 0 0 6 6l1.3-1.3a2 2 0 0 1 2.1-.4c.9.3 1.8.6 2.8.7a2 2 0 0 1 1.7 2z"
                    filled: true
                    size: 30
                }
                Pressable {
                    anchors.fill: parent
                    radius: Theme.cornerFor(width)
                    enabled: page.canCall
                    onClicked: page.call()
                }
            }
            Item {
                width: Theme.u(44)
                height: Theme.u(80)
                opacity: page.number.length > 0 ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Delete")
                Icon {
                    anchors.centerIn: parent
                    path: "M21 5H9l-6 7 6 7h12a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1zM17 9l-5 6M12 9l5 6"
                    size: 26
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: page.number.length > 0
                    onClicked: page.number = page.number.slice(0, -1)
                    onPressAndHold: page.number = ""
                }
            }
        }
    }

    EmergencyInfo {
        id: infoPage
        anchors.fill: parent
        info: page.info
        onCallRequested: (number) => {
            open = false
            page.number = number
            page.call()
        }
    }
}
