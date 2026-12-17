import QtQuick
import Wild.Ui

// A one-line message that fades in above the bottom bar and goes by
// itself ("3 items moved to the trash", "Could not copy Notes.txt").
Rectangle {
    id: toast
    property string text

    function show(t) {
        text = t
        shown = true
        hideTimer.restart()
    }
    property bool shown: false

    width: label.implicitWidth + Theme.u(36)
    height: Theme.u(44)
    radius: Theme.u(14)
    color: Theme.surface3
    opacity: shown ? 1 : 0
    visible: opacity > 0
    scale: shown ? 1 : 0.96
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
    Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    Label {
        id: label
        anchors.centerIn: parent
        text: toast.text
        size: 15
        weight: 500
    }

    Timer {
        id: hideTimer
        interval: 2600
        onTriggered: toast.shown = false
    }
}
