// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtWebEngine
import Wild.Ui
import WildBrowser

// A page asking for a file to upload. Platform level 1 has no file picker
// that reaches out of the sandbox (the document portal is not mounted in),
// so Browser offers what it can see: the Downloads folder its
// files:downloads permission opens. When the platform's picker arrives this
// sheet hands over to it.
SheetFrame {
    id: picker
    property var request: null
    property var files: []
    property var chosen: []
    readonly property bool multiple: !!request && request.mode === FileDialogRequest.FileModeOpenMultiple

    function show(r) {
        request = r
        files = Web.uploadableFiles()
        chosen = []
        open = true
    }
    function done(accept) {
        const r = request
        request = null
        open = false
        if (!r) {
            return
        }
        if (accept && chosen.length > 0) {
            r.dialogAccept(chosen.map(p => "file://" + p))
        } else {
            r.dialogReject()
        }
    }
    onClosed: done(false)

    Label {
        width: parent.width
        text: qsTr("Choose a file")
        size: 22
        weight: 600
    }
    Label {
        width: parent.width
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 14
        text: picker.files.length > 0 ? qsTr("From Downloads. The site gets only the file you choose.")
                                      : qsTr("Nothing in Downloads yet. Browser can only offer files from your Downloads folder for now.")
    }
    ListGroup {
        width: parent.width
        visible: picker.files.length > 0
        Repeater {
            model: picker.files.slice(0, 8)
            delegate: ListRow {
                required property var modelData
                title: modelData.name
                subtitle: modelData.size
                icon: modelData.image ? "camera" : "folder"
                chevron: false
                onClicked: {
                    if (picker.multiple) {
                        const i = picker.chosen.indexOf(modelData.path)
                        picker.chosen = i >= 0 ? picker.chosen.filter(p => p !== modelData.path) : [...picker.chosen, modelData.path]
                    } else {
                        picker.chosen = [modelData.path]
                        picker.done(true)
                    }
                }
                Icon {
                    visible: picker.chosen.indexOf(modelData.path) >= 0
                    name: "check"
                    size: 20
                    color: Theme.accent
                }
            }
        }
    }
    Button {
        width: parent.width
        visible: picker.multiple && picker.chosen.length > 0
        text: qsTr("Upload %n", "", picker.chosen.length)
        style: "primary"
        onClicked: picker.done(true)
    }
    Button {
        width: parent.width
        text: qsTr("Cancel")
        style: "secondary"
        onClicked: picker.done(false)
    }
}
