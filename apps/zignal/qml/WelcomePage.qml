import QtQuick
import Wild.Ui
import Zignal

// First start, on the Welcome board's layout: the mark, a title, three
// plain lines about what this is, and the two ways in.
Item {
    id: page
    property var app
    property Item pageStack

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Column {
        id: intro
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(28)
        anchors.rightMargin: Theme.u(28)
        y: Theme.topInset + Theme.u(80)
        spacing: 0

        Mark {
            anchors.horizontalCenter: parent.horizontalCenter
            size: 76
        }
        Gap { size: 30 }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: Branding.appName
            size: 34
            weight: 700
            tracking: -0.02
            Accessible.role: Accessible.Heading
        }
        Gap { size: 12 }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Private messages with anyone on Signal.")
            size: 17
            color: Theme.textSecondary
        }
        Gap { size: 34 }

        Repeater {
            model: [
                { icon: "lock", title: qsTr("Encrypted end to end"),
                  body: qsTr("Messages are locked on this phone and only open on theirs. Signal's servers cannot read them.") },
                { icon: "phone", title: qsTr("Your number or a link"),
                  body: qsTr("Make this phone your main Signal device, or link it to the phone you use Signal on now.") },
                { icon: "info", title: qsTr("Independent"),
                  body: qsTr("%1 is made for Wild OS on Signal's open source library. It is not made or supported by Signal.").arg(Branding.appName) }
            ]
            delegate: Item {
                required property var modelData
                width: intro.width
                height: Math.max(Theme.u(36), texts.height) + Theme.u(18)
                Rectangle {
                    id: dot
                    width: Theme.u(36)
                    height: width
                    radius: width / 2
                    color: Theme.surface2
                    Icon {
                        anchors.centerIn: parent
                        name: modelData.icon
                        size: 18
                        color: Theme.textSecondary
                    }
                }
                Column {
                    id: texts
                    anchors.left: dot.right
                    anchors.leftMargin: Theme.u(18)
                    anchors.right: parent.right
                    spacing: Theme.u(2)
                    Label { text: modelData.title; size: 16; weight: 600; width: parent.width; wrapMode: Text.WordWrap }
                    Label { text: modelData.body; size: 14; color: Theme.textSecondary; width: parent.width; wrapMode: Text.WordWrap }
                }
            }
        }
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(20)
        anchors.rightMargin: Theme.u(20)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.bottomInset + Theme.u(28)
        spacing: Theme.u(12)

        Banner {
            width: parent.width
            visible: Signal.lastError.text !== undefined
            tone: "attention"
            title: errorTitle(Signal.lastError)
            body: qsTr("Try again. If it keeps happening, wait a while first.")
            function errorTitle(e) {
                if (!e || !e.kind) return ""
                if (e.kind === "no-internet") return qsTr("No connection to Signal")
                if (e.kind === "rate-limit") return qsTr("Signal asked us to slow down")
                if (e.action === "captcha") return qsTr("The check was not accepted")
                return qsTr("That did not work")
            }
        }
        Button {
            width: parent.width
            text: qsTr("Use this phone's number")
            enabled: Signal.state === "setup"
            onClicked: { Signal.clearError(); page.pageStack.push(page.app.registerPage, {}) }
        }
        Button {
            width: parent.width
            style: "secondary"
            text: qsTr("Link to my Signal phone")
            enabled: Signal.state === "setup"
            onClicked: { Signal.clearError(); page.pageStack.push(page.app.linkPage, {}) }
        }
    }
}
