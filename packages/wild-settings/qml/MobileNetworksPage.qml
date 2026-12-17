import QtQuick
import Wild.Ui
import WildSettings.Backend

// Select network automatically, turned off: the networks the modem finds
// in range, to register with one by hand, or Automatic to go back. The
// search is ModemManager's (Modem3gpp.Scan), which takes a minute or two.
Page {
    id: page
    title: qsTr("Choose network")

    Component.onCompleted: Mobile.scanNetworks()

    Gap { size: 16 }

    Group {
        GlyphRow {
            glyph: "sim"
            title: qsTr("Automatic")
            subtitle: qsTr("The SIM picks the network, as it does from new")
            onClicked: {
                Mobile.selectNetwork("", "")
                page.back()
            }
        }
    }

    Heading { text: qsTr("Networks in range") }

    Group {
        visible: Mobile.networks.length > 0
        Repeater {
            model: Mobile.networks
            delegate: GlyphRow {
                required property var modelData
                glyph: "sim"
                title: modelData.name
                subtitle: modelData.current ? qsTr("In use")
                        : modelData.forbidden ? qsTr("Your SIM may not use this network") : ""
                enabled: !modelData.forbidden
                onClicked: {
                    Mobile.selectNetwork(modelData.code, modelData.name)
                    page.back()
                }
            }
        }
    }

    Note {
        visible: Mobile.scanning
        text: qsTr("Looking for networks. This takes a minute or two.")
    }
    Note {
        visible: !Mobile.scanning && Mobile.networks.length === 0 && Mobile.error === ""
        text: qsTr("No networks found.")
    }
    Note {
        visible: Mobile.error !== ""
        text: Mobile.error
        color: Theme.privacyOn
    }
}
