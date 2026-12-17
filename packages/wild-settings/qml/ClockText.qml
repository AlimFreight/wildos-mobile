import QtQuick
import Wild.Ui

// "09:41" in one of the four lock screen clock faces (style.conf
// lock/clockStyle): 0 thin, 1 bold, 2 serif, 3 rounded. size is in design
// points. The design's serif (Fraunces) and rounded (Nunito) faces are used
// when installed; otherwise the closest system face stands in.
Text {
    property int face: 0
    property real size: 40

    readonly property var families: Qt.fontFamilies()
    function pick(list) {
        for (let i = 0; i < list.length; ++i) {
            if (families.indexOf(list[i]) >= 0) return list[i]
        }
        return list[list.length - 1]
    }

    text: "09:41"
    color: "#ffffff"
    font.family: face === 2 ? pick(["Fraunces", "Georgia", "DejaVu Serif", "serif"])
               : face === 3 ? pick(["Nunito", Theme.fontUi]) : Theme.fontClock
    font.weight: face === 0 ? 200 : face === 2 ? 400 : 700
    font.pixelSize: Theme.u(size)
    font.letterSpacing: Theme.u(size) * (face === 0 ? -0.05 : face === 1 ? -0.04 : face === 2 ? -0.03 : -0.02)
    renderType: Text.QtRendering
}
