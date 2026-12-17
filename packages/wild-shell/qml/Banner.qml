import QtQuick
import WildShell
import WildShell.Backend

// A new notification pops in at the top with a light spring
// (cubic-bezier(.2, 1.2, .4, 1), 450 ms) and leaves after five seconds.
// Tap it to open the app: its default action, else its desktop entry, else
// the pull-down. Pull it down to open the pull-down, as from the top edge
// (it covers the edge while it shows); swipe up to dismiss.
Item {
    id: banner
    property bool showing: false
    property string appName
    property string appIcon
    property string summary
    property string body
    property int notificationId: 0
    // Kept from when it arrived, as the notification may be gone by the tap.
    property string desktopEntry
    signal openShade()
    // running: only bring its window up, never start it, as the default
    // action already wakes the app.
    signal openApp(string appKey, bool running)

    function open() {
        const id = banner.notificationId
        if (Notifications.hasDefaultAction(id)) {
            Notifications.activate(id)
            if (banner.desktopEntry !== "" && Apps.installed(banner.desktopEntry)) banner.openApp(banner.desktopEntry, true)
        } else if (banner.desktopEntry !== "" && Apps.installed(banner.desktopEntry)) {
            Notifications.dismiss(id)
            banner.openApp(banner.desktopEntry, false)
        } else {
            banner.openShade()
        }
    }

    Connections {
        target: Notifications
        function onArrived(id, appName, appIcon, summary, body) {
            banner.notificationId = id
            banner.desktopEntry = Notifications.appOf(id)
            banner.appName = appName
            banner.appIcon = appIcon
            banner.summary = summary
            banner.body = body
            banner.showing = true
            card.y = Theme.u(10)
            pop.restart()
            hideTimer.restart()
        }
    }

    Timer {
        id: hideTimer
        // Settings > Accessibility > Time to take action.
        interval: Style.bannerSeconds * 1000
        onTriggered: leave.restart()
    }

    Card {
        id: card
        x: Theme.u(10)
        width: parent.width - Theme.u(20)
        height: Theme.u(84)
        radius: Theme.radiusControl
        opacity: 0

        Row {
            anchors.fill: parent
            anchors.margins: Theme.u(14)
            anchors.leftMargin: Theme.u(16)
            spacing: Theme.u(12)
            AppIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: Theme.u(40)
                shadow: false
                source: banner.appIcon.startsWith("qrc:/qt/qml/WildShell/assets/icons/") ? banner.appIcon : Apps.icon(banner.appName)
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - Theme.u(52)
                spacing: Theme.u(2)
                Text {
                    text: banner.appName
                    color: Theme.textSecondary
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(13)
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: banner.body !== "" ? banner.summary + "  " + banner.body : banner.summary
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(16)
                }
            }
        }

        TapHandler {
            onTapped: {
                leave.restart()
                banner.open()
            }
        }
        DragHandler {
            id: drag
            target: null
            xAxis.enabled: false
            property real dy: 0
            onTranslationChanged: if (active) {
                dy = translation.y
                // Down it gives a little, up it follows the finger.
                card.y = Theme.u(10) + (dy > 0 ? Math.min(Theme.u(24), dy * 0.3) : dy)
            }
            onActiveChanged: {
                if (active) {
                    dy = 0
                    hideTimer.stop()
                    return
                }
                if (dy > Theme.u(40)) {
                    leave.restart()
                    banner.openShade()
                } else if (dy < -Theme.u(20)) {
                    leave.restart()
                } else {
                    card.y = Theme.u(10)
                    hideTimer.restart()
                }
            }
        }
    }

    ParallelAnimation {
        id: pop
        NumberAnimation { target: card; property: "opacity"; from: 0; to: 1; duration: Theme.ms(450); easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: card; property: "scale"; from: 0.92; to: 1; duration: Theme.ms(450); easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
        NumberAnimation { target: card; property: "y"; from: Theme.u(20); to: Theme.u(10); duration: Theme.ms(450); easing.type: Easing.Bezier; easing.bezierCurve: [0.2, 1.2, 0.4, 1, 1, 1] }
    }

    SequentialAnimation {
        id: leave
        ParallelAnimation {
            NumberAnimation { target: card; property: "y"; to: -card.height; duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
            NumberAnimation { target: card; property: "opacity"; to: 0; duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
        ScriptAction { script: banner.showing = false }
    }
}
