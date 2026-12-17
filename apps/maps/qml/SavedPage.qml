import QtQuick
import Wild.Ui

// Saved places. They are kept in the app's own folder on this phone and
// never synced anywhere.
Page {
    id: page
    title: qsTr("Saved places")

    property var removing: null

    Gap { size: 8 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        anchors.rightMargin: Theme.u(Theme.sectionInset)
        visible: Maps.saved.length === 0
        topPadding: Theme.u(24)
        text: qsTr("Places you save show up here. Tap Save on any place on the map. They stay on this phone.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        visible: Maps.saved.length > 0
        Repeater {
            model: Maps.saved
            delegate: ListRow {
                required property var modelData
                width: parent ? parent.width : 0
                title: modelData.title
                subtitle: [modelData.address, modelData.distance].filter(s => s && s.length > 0).join(" · ")
                iconStyle: "circle"
                icon: "location"
                chevron: false
                minHeight: 66
                onClicked: {
                    Maps.showSaved(modelData.id)
                    page.pageStack.pop()
                }
                Item {
                    width: Theme.u(44)
                    height: Theme.u(44)
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Remove %1").arg(modelData.title)
                    Icon { anchors.centerIn: parent; name: "trash"; size: 20; color: Theme.textSecondary }
                    Pressable {
                        anchors.fill: parent
                        radius: width / 2
                        onClicked: page.removing = modelData
                    }
                }
            }
        }
    }

    overlay: ConfirmSheet {
        anchors.fill: parent
        open: page.removing !== null
        title: qsTr("Remove %1?").arg(page.removing ? page.removing.title : "")
        body: qsTr("It is taken off your saved places on this phone.")
        confirmText: qsTr("Remove")
        destructive: true
        onConfirmed: { Maps.removeSaved(page.removing.id); page.removing = null }
        onCancelled: page.removing = null
    }
}
