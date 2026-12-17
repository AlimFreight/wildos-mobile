import QtQuick
import Wild.Ui
import WildSettings.Backend

// Send files from Settings > Computer: pick files in the phone's folders and
// send them to the paired computer, which puts them in its Downloads.
// Opens in Pictures, newest first, as photos are what people send most.
Page {
    id: page
    objectName: "send-files-page"
    title: folder === Sys.home() ? qsTr("Send files") : folder.split("/").pop()

    property string folder: Sys.exists(Sys.home() + "/Pictures") ? Sys.home() + "/Pictures" : Sys.home()
    property var picked: []
    readonly property var entries: Link.listFiles(folder)

    function toggle(path) {
        const i = picked.indexOf(path)
        const next = picked.slice()
        if (i >= 0) next.splice(i, 1)
        else next.push(path)
        picked = next
    }

    readonly property string up: folder === Sys.home() ? "" : folder.substring(0, folder.lastIndexOf("/"))

    Gap { size: 8 }

    Group {
        visible: page.entries.length > 0 || page.up.length > 0
        ListRow {
            objectName: "send-files-up"
            visible: page.up.length > 0
            icon: "back"
            title: page.up === Sys.home() ? qsTr("Home") : page.up.split("/").pop()
            chevron: false
            minHeight: 56
            onClicked: page.folder = page.up
        }
        Repeater {
            model: page.entries
            ListRow {
                required property var modelData
                icon: modelData.folder ? "folder" : ""
                iconPath: modelData.folder ? "" : "M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8zM14 3v5h5"
                title: modelData.name
                value: modelData.folder ? "" : Sys.size(modelData.size)
                chevron: modelData.folder
                minHeight: 56
                onClicked: modelData.folder ? page.folder = modelData.path : page.toggle(modelData.path)
                Icon {
                    visible: !modelData.folder
                    name: "check"
                    size: 22
                    color: Theme.accent
                    opacity: page.picked.indexOf(modelData.path) >= 0 ? 1 : 0
                }
            }
        }
    }

    Note {
        visible: page.entries.length === 0
        text: qsTr("Nothing here")
    }

    Gap { size: 16 }

    Button {
        objectName: "send-files-send"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        enabled: page.picked.length > 0
        text: page.picked.length <= 1 ? qsTr("Send") : qsTr("Send %1").arg(page.picked.length)
        onClicked: {
            Link.sendFiles(page.picked)
            page.pageStack.pop()
        }
    }

    Gap { size: 24 }
}
