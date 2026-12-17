import QtQuick
import WildShell
import WildShell.Backend

// Press and hold on an app (LongPress board): the screen darkens, the app
// lifts, and a menu opens above it with the app's own quick actions (its
// desktop actions), Edit home, App info and Uninstall. Apps that came with
// the phone cannot be uninstalled; on home they offer Remove from home
// instead, in All apps Add to home.
Item {
    id: menu
    property string appKey
    property bool onHome: true
    property bool fromHome: true
    property rect iconRect
    readonly property bool shown: appKey !== ""
    property bool confirmUninstall: false

    signal editHome()
    signal launchApp(string appKey)
    signal removeFromHome(string appKey)
    signal addToHome(string appKey)
    signal appInfoOpened()

    visible: shown || shade.opacity > 0
    enabled: shown

    PreviewData { id: preview }

    function openFor(button, isOnHome) {
        const p = button.icon.mapToItem(menu, 0, 0)
        iconRect = Qt.rect(p.x, p.y, button.icon.width, button.icon.height)
        onHome = isOnHome
        confirmUninstall = false
        appKey = button.appKey
        actions.model = Apps.actions(appKey)
    }
    function close() {
        appKey = ""
        confirmUninstall = false
    }

    // Home at 35 percent behind a further 45 percent black (LongPress board).
    Rectangle {
        id: shade
        anchors.fill: parent
        color: "black"
        opacity: menu.shown ? 0.86 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        MouseArea { anchors.fill: parent; onClicked: menu.close() }
    }

    // The lifted app (scale 1.12 over 350 ms, label in semibold).
    Item {
        id: lifted
        visible: menu.shown
        x: menu.iconRect.x - (width - menu.iconRect.width) / 2
        y: menu.iconRect.y
        width: Theme.u(93.5)
        height: liftIcon.height + Theme.u(8) + liftLabel.height
        transformOrigin: Item.Top
        scale: menu.shown ? 1.12 : 1
        Behavior on scale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        z: 2
        AppIcon {
            id: liftIcon
            anchors.horizontalCenter: parent.horizontalCenter
            size: menu.iconRect.width
            source: menu.appKey !== "" ? Apps.icon(menu.appKey) : ""
        }
        Text {
            id: liftLabel
            anchors.top: liftIcon.bottom
            anchors.topMargin: Theme.u(8)
            anchors.horizontalCenter: parent.horizontalCenter
            visible: Style.homeSize !== "large" || !menu.fromHome
            text: menu.appKey !== "" ? Apps.name(menu.appKey) : ""
            color: Theme.wallText
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(14)
            font.weight: Theme.weight(Font.DemiBold)
        }
        MouseArea {
            anchors.fill: parent
            onClicked: {
                const key = menu.appKey
                menu.close()
                menu.launchApp(key)
            }
        }
    }

    Rectangle {
        id: card
        visible: menu.shown
        width: Theme.u(268)
        height: column.height + 2
        radius: Theme.radiusControl
        color: Theme.card
        clip: true
        z: 1
        readonly property bool above: menu.iconRect.y - Theme.u(60) > height
        x: Math.max(Theme.u(24), Math.min(menu.width - Theme.u(24) - width, menu.iconRect.x + menu.iconRect.width / 2 - Theme.u(124)))
        y: above ? menu.iconRect.y + Theme.u(17) - height
                 : menu.iconRect.y + menu.iconRect.height * 1.12 + Theme.u(34)

        opacity: menu.shown ? 1 : 0
        transform: Scale {
            origin.x: card.width * 0.3
            origin.y: card.above ? card.height : 0
            xScale: menu.shown ? 1 : 0.85
            yScale: xScale
            Behavior on xScale { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtBounce.spring; damping: Motion.qtBounce.damping; epsilon: 0.001 } }
        }
        Behavior on opacity { NumberAnimation { duration: Theme.ms(420); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

        Column {
            id: column
            x: 1
            y: 1
            width: parent.width - 2
            readonly property bool hasQuick: actions.count > 0 || people.count > 0

            Text {
                visible: column.hasQuick
                width: parent.width
                leftPadding: Theme.u(16)
                topPadding: Theme.u(12)
                bottomPadding: Theme.u(6)
                text: "Quick actions"
                color: Theme.textSecondary
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(13)
                font.weight: Theme.weight(Font.DemiBold)
            }
            Repeater {
                id: actions
                MenuRow {
                    required property var modelData
                    required property int index
                    width: column.width
                    divider: index > 0
                    text: modelData.name
                    glyph: /^new\b/i.test(modelData.name) ? "M12 5v14M5 12h14" : ""
                    glyphStroke: 2
                    onClicked: {
                        Apps.launchAction(menu.appKey, modelData.id)
                        menu.close()
                    }
                }
            }
            // The board's people under Messages: preview data only, as the
            // phone has no favourite contacts to offer yet.
            Repeater {
                id: people
                model: preview.on && Apps.iconKey(menu.appKey) === "messages" ? preview.favourites.slice(0, 2) : []
                MenuRow {
                    required property var modelData
                    width: column.width
                    height: Theme.u(54)
                    divider: true
                    text: modelData.name
                    avatar: modelData
                    onClicked: menu.close()
                }
            }
            Rectangle {
                visible: column.hasQuick
                width: parent.width
                height: Theme.u(8)
                color: Theme.bgSheet
            }
            MenuRow {
                width: column.width
                visible: menu.fromHome
                text: "Edit home"
                glyph: "M4.5 3h4a1.5 1.5 0 0 1 1.5 1.5v4a1.5 1.5 0 0 1 -1.5 1.5h-4a1.5 1.5 0 0 1 -1.5 -1.5v-4a1.5 1.5 0 0 1 1.5 -1.5zM15.5 3h4a1.5 1.5 0 0 1 1.5 1.5v4a1.5 1.5 0 0 1 -1.5 1.5h-4a1.5 1.5 0 0 1 -1.5 -1.5v-4a1.5 1.5 0 0 1 1.5 -1.5zM4.5 14h4a1.5 1.5 0 0 1 1.5 1.5v4a1.5 1.5 0 0 1 -1.5 1.5h-4a1.5 1.5 0 0 1 -1.5 -1.5v-4a1.5 1.5 0 0 1 1.5 -1.5zM17.5 14v7M14 17.5h7"
                onClicked: {
                    menu.close()
                    menu.editHome()
                }
            }
            // In All apps an app already on home that came with the phone
            // had App info alone, so this row always shows there.
            MenuRow {
                width: column.width
                visible: !menu.fromHome
                text: menu.onHome ? "Remove from home" : "Add to home"
                glyph: menu.onHome ? "M5 12h14" : "M12 5v14M5 12h14"
                glyphStroke: 2
                onClicked: {
                    if (menu.onHome) menu.removeFromHome(menu.appKey)
                    else menu.addToHome(menu.appKey)
                    menu.close()
                }
            }
            MenuRow {
                width: column.width
                divider: true
                text: "App info"
                glyph: "M12 3a9 9 0 1 1 0 18a9 9 0 1 1 0 -18zM12 11v6M12 7.5v.5"
                onClicked: {
                    Apps.openAppInfo(menu.appKey)
                    menu.close()
                    menu.appInfoOpened()
                }
            }
            MenuRow {
                width: column.width
                divider: true
                readonly property bool removable: Apps.removable(menu.appKey)
                visible: menu.fromHome || removable
                danger: true
                text: removable ? (menu.confirmUninstall ? "Tap again to uninstall" : "Uninstall") : "Remove from home"
                glyph: removable ? "M4 7h16M10 11v6M14 11v6M6 7l1 13h10l1-13M9 7V4h6v3" : "M5 12h14"
                onClicked: {
                    if (!removable) {
                        menu.removeFromHome(menu.appKey)
                        menu.close()
                    } else if (!menu.confirmUninstall) {
                        menu.confirmUninstall = true
                    } else {
                        Apps.uninstall(menu.appKey)
                        menu.close()
                    }
                }
            }
        }
    }

    Text {
        visible: menu.shown && menu.fromHome
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - Theme.u(56) - height
        text: "Keep holding and move to drag it"
        color: Theme.wallTextSecondary
        font.family: Theme.fontUi
        font.weight: Theme.weight(Font.Normal)
        font.pixelSize: Theme.u(13)
    }
}
