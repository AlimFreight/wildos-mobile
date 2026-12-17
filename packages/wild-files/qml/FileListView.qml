import QtQuick
import Wild.Ui
import WildFiles.Backend

// A list of files at the page's 16 point margins. Tap opens; long press
// starts selecting, as on Photos' grid, and then taps pick.
ListView {
    id: list
    property var app
    property var selection
    property alias mode: fileModel.mode
    property alias path: fileModel.path
    property alias query: fileModel.query
    property alias sort: fileModel.sort
    property alias foldersOnly: fileModel.foldersOnly
    readonly property alias files: fileModel
    readonly property alias paths: fileModel.paths
    // Off where a long press should not start selecting.
    property bool selectable: true
    signal opened(string path, bool folder)

    clip: true
    boundsBehavior: Flickable.DragOverBounds
    pressDelay: 60
    reuseItems: true
    bottomMargin: Theme.u(24) + Theme.bottomInset

    model: FileList { id: fileModel }

    delegate: FileRow {
        id: entry
        required property int index
        required path
        required name
        required kind
        required property bool folder
        required thumb
        required detail
        required value

        width: list.width
        inset: Theme.u(16)
        app: list.app
        first: index === 0
        last: index === list.count - 1
        selecting: !!list.selection && list.selection.selecting
        picked: !!list.selection && list.selection.selected[path] === true
        onClicked: {
            if (selecting) list.selection.toggle(path)
            else list.opened(path, folder)
        }
        onPressAndHold: if (list.selectable && list.selection) list.selection.start(path)
    }
}
