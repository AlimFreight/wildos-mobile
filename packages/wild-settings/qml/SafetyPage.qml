import QtQuick
import Wild.Ui
import WildSettings.Backend

// Safety and emergency: emergency contacts and medical information, kept
// in ~/.config/wildos/emergency.conf for the lock screen's emergency path
// (the shell's power menu Emergency shows them without unlocking), and
// emergency alerts, the same switch as the Emergency alerts page (the kinds
// are there), which wild-mobile sets on the modem's cell broadcast.
Page {
    id: page
    title: qsTr("Safety and emergency")

    IniFile { id: conf; name: "emergency" }
    readonly property var contacts: conf.revision >= 0 ? conf.listValue("contacts") : []
    readonly property bool onLock: conf.revision >= 0 && conf.boolValue("showOnLockScreen", true)
    readonly property int medicalCount: conf.revision >= 0
        ? ["name", "bloodType", "allergies", "medications", "conditions", "notes"].filter(k => String(conf.value("medical/" + k, "")).length > 0).length : 0

    function addContact() {
        const p = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), { title: qsTr("Name"), allowEmpty: false, saveText: qsTr("Next") })
        p.saved.connect(name => {
            Qt.callLater(() => {
                const q = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                    title: qsTr("Phone number for %1").arg(name), allowEmpty: false, hints: Qt.ImhDialableCharactersOnly })
                q.saved.connect(number => conf.setValue("contacts", page.contacts.concat([name + "|" + number])))
            })
        })
    }
    property string removing: ""

    Gap { size: 16 }

    Group {
        GlyphRow {
            glyph: "sos"
            title: qsTr("Emergency call")
            subtitle: qsTr("Hold the power button, then tap Emergency. Works without unlocking.")
            chevron: false
            interactive: false
        }
    }

    Heading { text: qsTr("Emergency contacts") }

    Group {
        Repeater {
            model: page.contacts
            delegate: ListRow {
                required property string modelData
                icon: "person"
                minHeight: 66
                title: modelData.split("|")[0]
                subtitle: modelData.split("|")[1] || ""
                chevron: false
                onClicked: page.removing = modelData
            }
        }
        GlyphRow {
            objectName: "safety-add-contact"
            icon: "plus"
            title: qsTr("Add emergency contact")
            onClicked: page.addContact()
        }
    }

    Heading { text: qsTr("Medical information") }

    Group {
        GlyphRow {
            objectName: "safety-medical"
            glyph: "heart"
            title: qsTr("Medical information")
            subtitle: page.medicalCount === 0 ? qsTr("Add blood type, allergies and medicines")
                    : page.medicalCount === 1 ? qsTr("1 detail added") : qsTr("%1 details added").arg(page.medicalCount)
            onClicked: page.pageStack.push(Qt.resolvedUrl("MedicalPage.qml"))
        }
        SwitchRow {
            icon: "lock"
            title: qsTr("Show on the lock screen")
            subtitle: qsTr("Anyone helping you can see contacts and medical information from Emergency without unlocking")
            checked: page.onLock
            onToggled: (on) => conf.setValue("showOnLockScreen", on)
        }
    }

    Heading { text: qsTr("Emergency alerts") }

    Group {
        SwitchRow {
            objectName: "safety-alerts"
            readonly property string why: TreeStore.whyNow("alerton")
            icon: "warning"
            title: qsTr("Wireless emergency alerts")
            subtitle: why !== "" ? why : qsTr("Warnings from the authorities about danger nearby")
            enabled: why === ""
            checked: why === "" && TreeStore.switchOn("alerton", true)
            onToggled: (on) => TreeStore.setSwitch("alerton", on)
        }
    }

    overlay: [
        ConfirmSheet {
            open: page.removing.length > 0
            title: qsTr("Remove %1?").arg(page.removing.split("|")[0])
            body: qsTr("They will no longer show as an emergency contact.")
            confirmText: qsTr("Remove")
            onConfirmed: {
                conf.setValue("contacts", page.contacts.filter(c => c !== page.removing))
                page.removing = ""
            }
            onCancelled: page.removing = ""
        }
    ]
}
