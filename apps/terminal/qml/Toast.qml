import QtQuick
import Wild.Ui

// A one-line message that fades in and goes by itself ("Public key copied").
Rectangle {
    id: toast
    property string text
    property bool shown: false

    function show(t) {
        text = t
        shown = true
        hideTimer.restart()
    }

    width: Math.min(parent ? parent.width - Theme.u(32) : Theme.u(358), label.implicitWidth + Theme.u(36))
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
        width: Math.min(implicitWidth, toast.width - Theme.u(36))
        text: toast.text
        size: 15
        weight: 500
        elide: Text.ElideRight
    }
    Timer {
        id: hideTimer
        interval: 2600
        onTriggered: toast.shown = false
    }
}
