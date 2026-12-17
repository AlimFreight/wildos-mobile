import QtQuick
import Wild.Ui

AppWindow {
    id: win
    title: qsTr("VPN")
    color: Theme.bgApp
    initialPage: Component { HomePage {} }
}
