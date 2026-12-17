import QtQuick
import Wild.Ui

// A configuration from another provider: a file in Downloads or one copied
// to the clipboard. The sheet says what it is and where it connects before
// anything is added.
Page {
    id: page
    title: qsTr("Add a configuration")

    property var files: vpn.configFiles()
    property string pending: ""
    property var info: ({})

    function look(text, fileName) {
        vpn.clearError()
        page.info = vpn.inspect(text, fileName)
        page.pending = text
        nameField.text = page.info.name || ""
    }

    Connections {
        target: vpn
        function onImported(uuid, name) {
            page.pending = ""
            page.pageStack.popTo(page.pageStack.pages[0])
        }
    }

    // Reads the clipboard through a text field, the only way QML has.
    TextEdit { id: clip; visible: false }

    Gap { size: 8 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Download the WireGuard or OpenVPN file from your provider's website (Mullvad, Proton and IVPN all offer one) and it shows up here.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 16 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("In Downloads")
    }
    Gap { size: 10 }
    ListGroup {
        visible: page.files.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: page.files
            ListRow {
                required property var modelData
                icon: "key"
                minHeight: 66
                title: modelData.name
                subtitle: modelData.kind + (modelData.server ? ", " + modelData.server : "")
                onClicked: page.look(vpn.readFile(modelData.path), modelData.name)
            }
        }
    }
    Label {
        visible: page.files.length === 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: vpn.downloadsAvailable ? qsTr("No .conf or .ovpn files are in Downloads.") : qsTr("VPN cannot reach Downloads on this phone.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 12 }

    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(10)
        Button {
            width: (parent.width - parent.spacing) / 2
            size: "medium"
            style: "secondary"
            text: qsTr("Look again")
            onClicked: page.files = vpn.configFiles()
        }
        Button {
            width: (parent.width - parent.spacing) / 2
            size: "medium"
            style: "secondary"
            text: qsTr("Paste")
            onClicked: {
                clip.text = ""
                clip.paste()
                page.look(clip.text, "")
                clip.text = ""
            }
        }
    }

    Gap { size: 12 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        visible: vpn.error.length > 0 && page.pending.length === 0
        text: vpn.error
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    overlay: Item {
        anchors.fill: parent
        visible: page.pending.length > 0 || scrim.opacity > 0
        Rectangle {
            id: scrim
            anchors.fill: parent
            color: "black"
            opacity: page.pending.length > 0 ? 0.5 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
            MouseArea { anchors.fill: parent; enabled: page.pending.length > 0; onClicked: page.pending = "" }
        }
        Sheet {
            open: page.pending.length > 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: Theme.u(440)
            onClosed: page.pending = ""

            Label {
                width: parent.width
                text: page.info.error ? qsTr("This file cannot be used")
                    : page.info.kind === "wireguard" ? qsTr("WireGuard configuration") : qsTr("OpenVPN configuration")
                size: 20
                weight: 600
            }
            Label {
                width: parent.width
                text: page.info.error ? page.info.error
                    : qsTr("Connects to %1.").arg((page.info.servers || []).join(", "))
                      + ((page.info.warnings || []).length > 0 ? "\n" + page.info.warnings.join("\n") : "")
                color: page.info.error ? Theme.textDestructive : Theme.textSecondary
                size: 15
                wrapMode: Text.WordWrap
            }
            TextField {
                id: nameField
                visible: !page.info.error
                width: parent.width
                placeholder: qsTr("Name, such as Mullvad London")
            }
            Label {
                width: parent.width
                visible: vpn.error.length > 0
                text: vpn.error
                color: Theme.textDestructive
                size: 14
                wrapMode: Text.WordWrap
            }
            Button {
                visible: !page.info.error
                width: parent.width
                text: qsTr("Add")
                busy: vpn.busy
                onClicked: vpn.importConfig(page.pending, nameField.text)
            }
        }
    }
}
