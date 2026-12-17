import QtQuick
import Wild.Ui

// The platform file picker: the person's folders as a Wild.Ui page, rows
// for folders and files, and one action at the bottom that says what
// happens. The asking app is named under the title, with what it will get.
AppWindow {
    id: win
    title: header
    color: Theme.bgApp

    readonly property bool multiple: pickMode === "open-multiple"
    readonly property bool folderMode: pickMode === "folder"
    readonly property bool saveMode: pickMode === "save"
    readonly property string header: pickTitle.length > 0 ? pickTitle
        : folderMode ? qsTr("Choose a folder") : saveMode ? qsTr("Save") : multiple ? qsTr("Choose files") : qsTr("Choose a file")
    property var chosen: []
    property bool keep: false

    function finish(paths) {
        folder.choose(keep ? ["#keep"].concat(paths) : paths)
    }

    initialPage: Component {
        Page {
            id: page
            title: win.header
            background: Theme.bgApp
            bottomPadding: 140
            onBack: folder.atHome ? folder.cancel() : folder.up()

            Label {
                x: Theme.u(22)
                width: parent.width - 2 * x
                bottomPadding: Theme.u(12)
                text: win.folderMode ? qsTr("For %1. It gets this folder and nothing else.").arg(pickApp)
                    : win.saveMode ? qsTr("For %1. It can write only the file you save.").arg(pickApp)
                    : qsTr("For %1. It sees only what you choose.").arg(pickApp)
                size: 14
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Label {
                x: Theme.u(22)
                bottomPadding: Theme.u(6)
                visible: !folder.atHome
                text: folder.title
                size: 17
                weight: 600
            }

            Repeater {
                model: folder.entries
                delegate: ListRow {
                    required property var modelData
                    x: Theme.u(16)
                    width: page.width - 2 * x
                    title: modelData.name
                    subtitle: modelData.detail
                    icon: modelData.dir ? "folder" : "text"
                    chevron: modelData.dir
                    titleColor: win.chosen.indexOf(modelData.path) >= 0 ? Theme.accent : Theme.textPrimary
                    onClicked: {
                        if (modelData.dir) {
                            folder.enter(modelData.path)
                        } else if (win.multiple) {
                            const i = win.chosen.indexOf(modelData.path)
                            win.chosen = i >= 0 ? win.chosen.filter(p => p !== modelData.path)
                                                : win.chosen.concat([modelData.path])
                        } else if (!win.saveMode) {
                            win.finish([modelData.path])
                        } else {
                            nameField.text = modelData.name
                        }
                    }
                }
            }
            Label {
                x: Theme.u(22)
                visible: folder.entries.length === 0
                topPadding: Theme.u(24)
                text: win.folderMode ? qsTr("No folders here") : qsTr("Nothing here")
                size: 15
                color: Theme.textSecondary
            }

            overlay: Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: actions.implicitHeight + Theme.u(24) + Theme.bottomInset
                color: Theme.bgApp

                Column {
                    id: actions
                    x: Theme.u(16)
                    y: Theme.u(12)
                    width: parent.width - 2 * x
                    spacing: Theme.u(12)

                    SearchField {
                        id: nameField
                        width: parent.width
                        visible: win.saveMode
                        placeholder: qsTr("File name")
                        text: pickName
                    }
                    Item {
                        width: parent.width
                        height: Theme.u(44)
                        visible: win.folderMode && offerKeep
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - keepSwitch.width - Theme.u(12)
                            text: qsTr("Keep access after %1 closes").arg(pickApp)
                            size: 15
                            wrapMode: Text.WordWrap
                        }
                        Switch {
                            id: keepSwitch
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            checked: win.keep
                            onToggled: (on) => win.keep = on
                        }
                    }
                    Button {
                        width: parent.width
                        style: "primary"
                        visible: win.folderMode || win.saveMode || win.multiple
                        enabled: win.folderMode ? !folder.atHome
                               : win.saveMode ? nameField.text.trim().length > 0 && !folder.atHome
                               : win.chosen.length > 0
                        text: win.folderMode ? qsTr("Use %1").arg(folder.title)
                            : win.saveMode ? (folder.exists(nameField.text.trim()) ? qsTr("Replace %1").arg(nameField.text.trim())
                                                                                  : qsTr("Save here"))
                            : win.chosen.length === 1 ? qsTr("Choose 1 file") : qsTr("Choose %1 files").arg(win.chosen.length)
                        onClicked: {
                            if (win.folderMode) win.finish([folder.path])
                            else if (win.saveMode) win.finish([folder.path + "/" + nameField.text.trim().replace(/\//g, "")])
                            else win.finish(win.chosen)
                        }
                    }
                    Button {
                        width: parent.width
                        style: "secondary"
                        text: qsTr("Cancel")
                        onClicked: folder.cancel()
                    }
                }
            }
        }
    }
}
