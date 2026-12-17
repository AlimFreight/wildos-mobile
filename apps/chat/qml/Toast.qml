import QtQuick
import Wild.Ui

// A short line at the bottom for things that went wrong or finished out of
// sight ("Saved to Downloads"), gone after three seconds.
Rectangle {
    id: toast
    function show(t) {
        label.text = t
        shown = true
        timer.restart()
    }
    property bool shown: false
    z: 100
    anchors.horizontalCenter: parent.horizontalCenter
    y: parent.height - height - Theme.u(110) + (shown ? 0 : Theme.u(16))
    width: Math.min(parent.width - Theme.u(32), label.implicitWidth + Theme.u(36))
    height: label.height + Theme.u(24)
    radius: Theme.u(Theme.radiusControl)
    color: Theme.surface3
    border.color: Theme.border
    border.width: 1
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
    Behavior on y { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
    Label {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, toast.parent.width - Theme.u(68))
        size: 15
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
    }
    Timer { id: timer; interval: 3000; onTriggered: toast.shown = false }
}
