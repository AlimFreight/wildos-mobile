import QtQuick
import Wild.Ui

// The board's typing bubble: three dots rising in turn every 1.2 s (m-dots).
Rectangle {
    id: typing
    width: dots.width + Theme.u(32)
    height: Theme.u(13 * 2 + 7)
    radius: Theme.u(22)
    bottomLeftRadius: Theme.u(8)
    color: Theme.surface2
    Accessible.name: qsTr("Typing")
    Row {
        id: dots
        anchors.centerIn: parent
        spacing: Theme.u(5)
        Repeater {
            model: 3
            Rectangle {
                id: dot
                required property int index
                width: Theme.u(7)
                height: width
                radius: width / 2
                color: "#9a9ca2"
                opacity: 0.5
                SequentialAnimation on y {
                    running: typing.visible && !Theme.reducedMotion
                    loops: Animation.Infinite
                    PauseAnimation { duration: dot.index * 150 }
                    NumberAnimation { to: -Theme.u(4); duration: 360; easing.type: Easing.InOutQuad }
                    NumberAnimation { to: 0; duration: 360; easing.type: Easing.InOutQuad }
                    PauseAnimation { duration: 480 - dot.index * 150 }
                }
                SequentialAnimation on opacity {
                    running: typing.visible && !Theme.reducedMotion
                    loops: Animation.Infinite
                    PauseAnimation { duration: dot.index * 150 }
                    NumberAnimation { to: 1; duration: 360 }
                    NumberAnimation { to: 0.5; duration: 360 }
                    PauseAnimation { duration: 480 - dot.index * 150 }
                }
            }
        }
    }
}
