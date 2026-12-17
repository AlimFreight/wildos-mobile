import QtQuick
import Wild.Ui

// A thumbnail or album cover: the picture cropped into a rounded shape over
// a #1d1f21 placeholder that shows while it loads or when there is none.
Rectangle {
    id: cover
    property string source
    property bool round: false
    property real corner: Theme.u(Theme.radiusThumb)

    radius: round ? width / 2 : corner
    color: Theme.surface2

    RoundedImage {
        anchors.fill: parent
        radius: cover.radius
        source: cover.source
        sourceSize: Qt.size(Math.ceil(cover.width * 2), Math.ceil(cover.height * 2))
        opacity: status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
    }
}
