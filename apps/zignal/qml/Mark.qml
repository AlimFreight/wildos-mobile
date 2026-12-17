import QtQuick
import Wild.Ui

// The app's icon, the same icon.svg the bundle installs, so a new icon is
// one file.
Image {
    property real size: 72
    width: Theme.u(size)
    height: width
    sourceSize.width: width * 2
    sourceSize.height: height * 2
    source: "qrc:/qt/qml/Zignal/icon.svg"
    smooth: true
    Accessible.ignored: true
}
