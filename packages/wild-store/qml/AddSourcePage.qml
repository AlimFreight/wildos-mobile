import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// Add source: the address the publisher gave, then what the site says it
// is and the fingerprint of its root key, which the person checks against
// the publisher's before adding. Every catalogue from it must be signed
// under that key from then on (docs/custom-repos.md).
Page {
    id: page
    title: qsTr("Add source")
    headerStyle: "nav"
    headerTopPadding: 54
    background: Theme.bgApp

    readonly property var found: Sources.found
    readonly property bool checked: !!found.url
    // Set while adding, so the button keeps its spinner until the source
    // and its catalogue are in.
    property bool adding: false

    function check() {
        address.input.focus = false
        Qt.inputMethod.hide()
        Sources.check(address.text)
    }

    Component.onCompleted: Sources.clear()
    Connections {
        target: Sources
        function onAdded(name) {
            Store.refresh()
            Window.window.pop()
        }
        function onStateChanged() { if (!Sources.busy) page.adding = false }
    }

    Item { width: 1; height: Theme.u(10) }
    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(18)
        bottomPadding: Theme.u(12)
        text: qsTr("Type or paste the address the publisher gave you.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    TextField {
        id: address
        x: Theme.u(16)
        width: parent.width - 2 * x
        placeholder: qsTr("apps.example.org")
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onAccepted: page.check()
        // What was found was for the old address; Add must never add
        // something other than what the page shows.
        onTextChanged: if (page.checked) Sources.clear()
    }

    Item { width: 1; height: Theme.u(12) }
    Button {
        x: Theme.u(16)
        width: parent.width - 2 * x
        visible: !page.checked
        enabled: address.text.trim().length > 0
        text: qsTr("Check")
        style: "primary"
        busy: Sources.busy && !page.adding
        onClicked: page.check()
    }

    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        visible: Sources.error.length > 0 && !Sources.busy
        topPadding: Theme.u(10)
        text: Sources.error
        size: 14
        weight: 500
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    // What the site says it is, checked: its catalogue is signed under the
    // root key shown.
    Column {
        width: parent.width
        visible: page.checked
        spacing: 0

        Rectangle {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: details.height + 2 * Theme.u(16)
            radius: Theme.u(16)
            color: "#1a1d23"

            Column {
                id: details
                x: Theme.u(16)
                y: Theme.u(16)
                width: parent.width - 2 * x
                spacing: Theme.u(4)
                Label {
                    width: parent.width
                    text: page.found.title || ""
                    size: 20
                    weight: 600
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    text: page.found.url || ""
                    size: 14
                    color: Theme.textSecondary
                    wrapMode: Text.WrapAnywhere
                }
                Label {
                    width: parent.width
                    visible: text.length > 0
                    topPadding: Theme.u(6)
                    text: page.found.description || ""
                    size: 15
                    color: Theme.textCardBody
                    wrapMode: Text.WordWrap
                }
                Label {
                    topPadding: Theme.u(6)
                    text: page.found.appCount === 1 ? qsTr("1 app") : qsTr("%1 apps").arg(page.found.appCount || 0)
                    size: 15
                }
                Item { width: 1; height: Theme.u(10) }
                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
                Item { width: 1; height: Theme.u(10) }
                Label {
                    text: (page.found.fingerprints || []).length > 1 ? qsTr("Root key fingerprints")
                                                                       : qsTr("Root key fingerprint")
                    size: 13
                    weight: 600
                    color: Theme.textSecondary
                }
                Repeater {
                    model: page.found.fingerprints || []
                    delegate: Label {
                        required property string modelData
                        width: details.width
                        topPadding: Theme.u(4)
                        text: modelData
                        size: 17
                        weight: 600
                        tracking: 0.02
                        wrapMode: Text.WordWrap
                        Accessible.name: qsTr("Fingerprint %1").arg(modelData)
                    }
                }
            }
        }

        Item { width: 1; height: Theme.u(12) }
        Banner {
            x: Theme.u(16)
            width: parent.width - 2 * x
            tone: "attention"
            title: qsTr("Only add sources you trust")
            body: qsTr("Apps from this source are not checked by Wild OS. Check that the fingerprint matches the one the publisher gave you.")
        }

        Item { width: 1; height: Theme.u(16) }
        Button {
            x: Theme.u(16)
            width: parent.width - 2 * x
            visible: !page.found.alreadyAdded
            text: qsTr("Add")
            style: "primary"
            busy: page.adding
            onClicked: {
                page.adding = true
                Sources.add()
            }
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            visible: !!page.found.alreadyAdded
            text: qsTr("This source is already on your phone.")
            size: 15
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }
}
