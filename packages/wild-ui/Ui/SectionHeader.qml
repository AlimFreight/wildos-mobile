import QtQuick

// A heading above a group. "plain" is the 15 point sentence-case heading
// (What apps can use); caps is the 13 point uppercase label (WALLPAPER).
Label {
    property bool caps: false
    size: caps ? Theme.typeCaps : Theme.typeSection
    weight: 600
    tracking: caps ? 0.04 : 0
    font.capitalization: caps ? Font.AllUppercase : Font.MixedCase
    color: Theme.textSecondary
    Accessible.role: Accessible.Heading
}
