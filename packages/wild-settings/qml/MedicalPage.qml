import QtQuick
import Wild.Ui
import WildSettings.Backend

// Medical information for the emergency path, in emergency.conf medical/*.
Page {
    id: page
    title: qsTr("Medical information")

    IniFile { id: conf; name: "emergency" }

    readonly property var fields: [
        { key: "name", title: qsTr("Name"), hint: qsTr("Your name") },
        { key: "bloodType", title: qsTr("Blood type"), hint: qsTr("For example, O negative") },
        { key: "allergies", title: qsTr("Allergies"), hint: qsTr("For example, penicillin") },
        { key: "medications", title: qsTr("Medicines"), hint: qsTr("What you take regularly") },
        { key: "conditions", title: qsTr("Medical conditions"), hint: qsTr("For example, asthma, diabetes") },
        { key: "notes", title: qsTr("Other notes"), hint: qsTr("Anything a first responder should know") }
    ]

    Gap { size: 16 }

    Group {
        Repeater {
            model: page.fields
            delegate: ListRow {
                required property var modelData
                readonly property string current: conf.revision >= 0 ? String(conf.value("medical/" + modelData.key, "")) : ""
                iconStyle: "none"
                minHeight: 60
                title: modelData.title
                subtitle: current.length > 0 ? current : qsTr("Not added")
                titleWeight: 500
                onClicked: {
                    const key = modelData.key
                    const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                        title: modelData.title, text: current, placeholder: modelData.hint })
                    p.saved.connect(v => v.length > 0 ? conf.setValue("medical/" + key, v) : conf.remove("medical/" + key))
                }
            }
        }
        SwitchRow {
            iconStyle: "none"
            minHeight: 60
            title: qsTr("Organ donor")
            checked: conf.revision >= 0 && conf.boolValue("medical/organDonor", false)
            onToggled: (on) => conf.setValue("medical/organDonor", on)
        }
    }

    Note { text: qsTr("Kept on this phone only. Shown from Emergency on the lock screen if you allow it in Safety and emergency.") }
}
