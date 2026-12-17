import QtQuick

// Read-only text people can select and copy, with the same touch selection
// as text fields (long press or double-tap a word, handles, Copy, Select
// all). Styled like Label.
TextEdit {
    id: text
    property real size: Theme.typeBody
    property int weight: 400

    readOnly: true
    selectByMouse: false
    wrapMode: TextEdit.Wrap
    textFormat: TextEdit.PlainText
    color: Theme.textPrimary
    selectionColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.45)
    selectedTextColor: Theme.textPrimary
    font.family: Theme.fontUi
    font.pixelSize: Theme.fs(size)
    font.weight: weight
    renderType: Text.QtRendering
    activeFocusOnPress: false

    TextSelection { input: text }
}
