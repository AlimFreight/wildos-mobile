import QtQuick
import Wild.Ui
import WildSettings.Backend

// Every installed app, leading to App info.
Page {
    id: page
    title: qsTr("Apps")

    Gap { size: 16 }

    SearchField {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: qsTr("Find an app")
    }

    Gap { size: 14 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 4
        visible: Apps.count > 0
        Repeater {
            model: Apps
            delegate: ListRow {
                required property string appKey
                required property string name
                required property string icon
                required property bool flatpak
                required property bool store
                visible: search.text.length === 0 || name.toLowerCase().indexOf(search.text.toLowerCase().trim()) >= 0
                iconSource: icon
                title: name
                subtitle: flatpak || store ? qsTr("From the store, sandboxed") : qsTr("Built in")
                minHeight: 64
                onClicked: page.pageStack.push(Qt.resolvedUrl("AppInfoPage.qml"), { appId: appKey })
            }
        }
    }
}
