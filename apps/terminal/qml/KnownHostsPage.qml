import QtQuick
import Wild.Ui

// The hosts ssh has learned to trust, from ~/.ssh/known_hosts. Forgetting
// one makes ssh ask again, with the host's fingerprint, on the next
// connection.
Page {
    id: page
    title: qsTr("Known hosts")
    headerStyle: "title"

    Component.onCompleted: app.refreshKnownHosts()

    Gap { size: 8 }

    ListGroup {
        visible: app.knownHosts.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: app.knownHosts
            BoardRow {
                required property var modelData
                icon: "server"
                title: modelData.host
                subtitle: modelData.type
                mono: true
                onClicked: {
                    forget.line = modelData.line
                    forget.title = qsTr("Forget %1?").arg(modelData.host)
                    forget.open = true
                }
                onHeld: clicked()
            }
        }
    }

    Label {
        visible: app.knownHosts.length === 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("None yet. The first time you connect to a host, ssh shows its fingerprint and asks whether to trust it; the ones you trust are listed here.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    overlay: ConfirmSheet {
        id: forget
        property int line: -1
        body: qsTr("Next time you connect, ssh asks again whether to trust it.")
        confirmText: qsTr("Forget host")
        onConfirmed: {
            app.forgetKnownHost(line)
            open = false
        }
    }
}
