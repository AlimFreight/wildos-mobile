import QtQuick
import Wild.Ui

// One account in the list: the service and the account above, the code
// large beside the time it has left. Tap copies; long press opens it.
Item {
    id: row
    property string uuid
    property string issuer
    property string name
    property string type
    property string code
    property int period: 30
    property real now: 0
    property bool showDivider: true
    signal copy()
    signal open()
    signal next()

    width: parent ? parent.width : 0
    implicitHeight: Theme.u(102)
    height: implicitHeight

    Accessible.role: Accessible.Button
    Accessible.name: (issuer.length > 0 ? issuer + ", " : "") + name + ", " + code.split("").join(" ")

    // Six digits read best in two groups of three, as most apps show them.
    function grouped(c) {
        if (c.length === 6 || c.length === 8) {
            const h = c.length / 2
            return c.slice(0, h) + " " + c.slice(h)
        }
        if (c.length === 7) return c.slice(0, 3) + " " + c.slice(3)
        return c
    }

    Rectangle {
        visible: row.showDivider
        width: parent.width
        height: 1
        color: Theme.divider
    }

    Pressable {
        anchors.fill: parent
        anchors.leftMargin: -Theme.u(Theme.groupPadding)
        anchors.rightMargin: -Theme.u(Theme.groupPadding)
        onClicked: row.copy()
        onPressAndHold: row.open()
    }

    Column {
        anchors.left: parent.left
        anchors.right: trailing.left
        anchors.rightMargin: Theme.u(12)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(2)
        Label {
            width: parent.width
            text: row.issuer.length > 0 ? row.issuer : row.name
            size: 15
            weight: 600
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            visible: row.issuer.length > 0 && row.name.length > 0
            text: row.name
            size: 13
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
        Label {
            text: row.code.length > 0 ? row.grouped(row.code) : qsTr("Cannot make a code")
            size: row.code.length > 0 ? 28 : 15
            weight: row.code.length > 0 ? 600 : 400
            tracking: row.code.length > 0 ? 0.04 : 0
            color: row.code.length > 0 ? Theme.textPrimary : Theme.textDestructive
            font.features: { "tnum": 1 }
        }
    }

    Item {
        id: trailing
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(44)
        height: width

        Countdown {
            anchors.centerIn: parent
            visible: row.type !== "hotp"
            period: row.period
            now: row.now
        }
        RoundButton {
            anchors.centerIn: parent
            visible: row.type === "hotp"
            icon: "restart"
            iconSize: 20
            Accessible.name: qsTr("Next code")
            onClicked: row.next()
        }
    }
}
