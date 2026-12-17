import QtQuick
import Wild.Ui
import WildSettings.Backend

// Language and regional formats, from the locales the phone has generated.
// Both go to the user's session and the phone's own setting (localed) and
// apply from the next start. The apps themselves are in English until they
// are translated, and the page says so.
Page {
    id: page
    title: qsTr("Languages")
    signal picked(string id)

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: Device.languages
            delegate: ListRow {
                required property var modelData
                title: modelData.name
                titleWeight: 500
                chevron: false
                onClicked: { Device.setLanguage(modelData.id); page.picked(modelData.id) }
                Icon {
                    visible: modelData.id.split(".")[0] === Device.language.split(".")[0]
                    name: "check"
                    size: 22
                    color: Theme.accent
                }
            }
        }
    }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(12)
        text: Device.languages.length > 1
            ? qsTr("Wild OS and its apps are in English until they are translated. Dates, times and other words the system supplies follow the language from the next time you start the phone.")
            : qsTr("This phone has only one language installed. Wild OS and its apps are in English until they are translated.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Regional formats") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Dates, times and numbers")
            value: Device.formatsName
            minHeight: 60
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("Regional formats"), current: Device.formats,
                    options: Device.formatLocales.map(l => ({ value: l.id, label: l.name, detail: l.sample })) })
                p.picked.connect(v => Device.setFormats(v))
            }
        }
    }

    Label {
        visible: Device.localeError.length > 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(12)
        text: Device.localeError
        size: 14
        color: Theme.privacyOn
        wrapMode: Text.WordWrap
    }

    Gap { size: 24 }
}
