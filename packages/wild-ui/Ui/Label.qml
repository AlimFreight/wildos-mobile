import QtQuick

// Text in the interface font. size is in design points and follows the
// user's text size; weight takes CSS numbers (400, 500, 600, 700), and Bold
// text in Accessibility raises it.
Text {
    property real size: Theme.typeBody
    property int weight: 400
    property real tracking: 0

    color: Theme.textPrimary
    font.family: Theme.fontUi
    font.pixelSize: Theme.fs(size)
    font.weight: Theme.weight(weight)
    font.letterSpacing: tracking * Theme.fs(size)
    textFormat: Text.PlainText
    renderType: Text.QtRendering
}
