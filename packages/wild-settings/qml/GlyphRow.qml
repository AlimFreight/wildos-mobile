import QtQuick
import Wild.Ui

// A Privacy-style row (40 point circle icon, 66 high). glyph is a Wild.Ui
// Icons name, or else a file in assets/glyphs for the glyphs Icons lacks.
ListRow {
    property string glyph
    readonly property bool glyphIsIcon: glyph.length > 0 && Icons[glyph] !== undefined
    icon: glyphIsIcon ? glyph : ""
    iconSource: glyph.length > 0 && !glyphIsIcon ? Qt.resolvedUrl("../assets/glyphs/" + glyph + ".svg") : ""
    minHeight: 66
}
