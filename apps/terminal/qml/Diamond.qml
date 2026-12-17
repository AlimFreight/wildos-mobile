import QtQuick

// A session's mark on the boards: a small square turned on its corner,
// the accent for a shell on the phone, green for SSH.
Rectangle {
    property real size: 7
    width: size
    height: size
    radius: 2
    rotation: 45
    antialiasing: true
}
