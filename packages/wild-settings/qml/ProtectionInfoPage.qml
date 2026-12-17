import QtQuick
import Wild.Ui
import WildSettings.Backend

// The plain threat model page (docs/threat-model.md, docs/spec.md).
Page {
    id: page
    title: qsTr("What Wild OS protects")

    component Point: Row {
        property string icon
        property string heading
        property string body
        x: Theme.u(22)
        width: parent.width - 2 * x
        spacing: Theme.u(14)
        Rectangle {
            width: Theme.u(40)
            height: width
            radius: width / 2
            color: Theme.surface2
            Icon {
                anchors.centerIn: parent
                name: parent.parent.icon
                size: 20
                color: Theme.shield
            }
        }
        Column {
            width: parent.width - Theme.u(54)
            spacing: Theme.u(2)
            Label { width: parent.width; text: heading; size: 16; weight: 600; wrapMode: Text.WordWrap }
            Label {
                width: parent.width
                text: body
                size: 14
                lineHeightMode: Text.FixedHeight
                lineHeight: Theme.fs(20)
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("What it protects") }
    Gap { size: 12 }
    Column {
        width: parent.width
        spacing: Theme.u(20)
        Point {
            icon: "lock"; heading: qsTr("A lost or stolen phone")
            body: Protection.restartAvailable
                  ? qsTr("Everything on the phone is encrypted. Without your PIN, someone holding it sees nothing, and after 18 hours locked it restarts so the keys leave memory.")
                  : qsTr("Everything on the phone is encrypted. Without your PIN, someone holding it sees nothing.")
        }
        // Only true while USB blocking is installed; it returns with the hardening layer.
        Point {
            icon: "usb"; heading: qsTr("Plugging into strange chargers")
            visible: Protection.usbLockAvailable
            body: qsTr("While the phone is locked, new USB devices are blocked. Only charging works.")
        }
        Point {
            icon: "eyeOff"; heading: qsTr("Being tracked")
            body: qsTr("Nothing is collected or sent. Each Wi-Fi network sees a different address, so networks cannot follow you from place to place.")
        }
        Point {
            icon: "camera"; heading: qsTr("Apps watching or listening")
            body: qsTr("Camera, microphone and location are off until an app asks and you say yes. Apps from the store run in a sandbox.")
        }
        Point {
            icon: "firewall"; heading: qsTr("Attacks over the network")
            body: qsTr("Nothing can connect to the phone unless the phone started the conversation.")
        }
    }

    Gap { size: 28 }
    SectionHeader { x: Theme.u(22); text: qsTr("What it cannot protect") }
    Gap { size: 12 }
    Column {
        width: parent.width
        spacing: Theme.u(20)
        Point {
            icon: "warning"; heading: qsTr("Someone with the phone and time")
            body: qsTr("Most phones that run Linux cannot lock their bootloader to Wild OS, so there is no verified boot. Someone with physical access could change the software below Wild OS.")
        }
        Point {
            icon: "key"; heading: qsTr("Someone who knows your PIN")
            body: qsTr("The PIN is the key to everything. Use one that is hard to guess and keep it to yourself.")
        }
        Point {
            icon: "globe"; heading: qsTr("What you send to others")
            body: qsTr("Messages, calls and websites are only as private as the services they use.")
        }
        Point {
            icon: "info"; heading: qsTr("Not the same as GrapheneOS")
            body: qsTr("Wild OS is hardened and private, but it does not match phones built around verified boot and hardware security chips.")
        }
    }
}
