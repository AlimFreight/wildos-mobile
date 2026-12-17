import QtQuick
import Wild.Ui

AppWindow {
    id: win
    title: qsTr("Terminal")
    color: TermColours.screenBg
    initialPage: Component { SessionPage {} }

    Toast {
        id: toast
        z: 100
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(120)
    }
    Connections {
        target: app
        function onMessage(text) { toast.show(text) }
    }
}
