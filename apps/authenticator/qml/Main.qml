import QtQuick
import Wild.Ui

// Authenticator: the vault's state picks the first page. Setting a password
// and unlocking replace the whole stack, so Back never returns to a locked
// screen and a locked vault never leaves its codes one swipe away.
AppWindow {
    id: win
    title: qsTr("Authenticator")
    color: Theme.bgApp

    initialPage: auth.state === "setup" ? setupPage : auth.state === "locked" ? lockPage : codesPage

    Component { id: setupPage; SetupPage {} }
    Component { id: lockPage; LockPage {} }
    Component { id: codesPage; CodesPage {} }

    Connections {
        target: auth
        function onStateChanged() {
            stack.replaceAll(auth.state === "unlocked" ? codesPage : auth.state === "locked" ? lockPage : setupPage)
            // The field that had the keyboard is gone with its page.
            Qt.callLater(Qt.inputMethod.hide)
        }
    }

    onActiveChanged: auth.setActive(active)

    // Recents shows the window as it was last drawn: cover the codes the
    // moment the app leaves the screen (Android's FLAG_SECURE, until the
    // platform has one; docs/platform.md).
    Rectangle {
        parent: win.contentItem
        anchors.fill: parent
        z: 1000
        visible: !win.active && auth.state === "unlocked"
        color: Theme.bgApp
        Image {
            anchors.centerIn: parent
            width: Theme.u(56)
            height: width
            source: Qt.resolvedUrl("../icon.svg")
            sourceSize: Qt.size(width, height)
        }
    }
}
