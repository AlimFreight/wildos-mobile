import QtQuick
import WildShell
import QtQuick.Effects
import WildShell.Backend

// One app in a grid: the icon over a 14pt label, 8pt apart (Home and Apps
// boards). Large icons (StyleHome board) are 74pt with no label.
// Tap opens the app. Press and hold reports held(); keep holding and move,
// or press and move in edit mode, and the button reports the drag to its
// grid through dragMoved() and dragEnded().
Item {
    id: button
    // On the wallpaper (home): white with a shadow. In All apps, on its
    // themed ground, the text colour.
    property bool onWall: true
    property string appKey
    // Customise home's 4 x 4 grid (60pt icons, 13pt labels) or 5 x 5 (50pt,
    // 11pt), as the build brief has them.
    property bool dense: Style.homeSize === "dense"
    property real iconSize: Theme.u(dense ? 50 : 60)
    property real labelSize: dense ? 11 : 13
    property bool showLabel: true
    property bool editing: false
    property bool canRemove: editing
    // The slot a dragged icon came from shows at a quarter opacity.
    property bool ghost: false
    property int wiggleIndex: 0
    property alias pressed: touch.pressed
    readonly property alias icon: icon

    signal launch(string appKey, point origin)
    signal held(Item button)
    signal dragStarted(Item button, point scenePos)
    signal dragMoved(point scenePos)
    signal dragEnded(point scenePos)
    signal remove(string appKey)
    // A swipe up that started on the button, for home's All apps gesture.
    signal swipedUp()
    // A pull down that started on the button, for home's pull-down: dy is
    // how far past the start it has gone.
    signal pullBegin()
    signal pullMove(real dy)
    signal pullEnd()
    property bool pulling: false
    // The same for a swipe up, for home's All apps, which comes up under
    // the finger: dy is how far up past the start it has gone.
    signal raiseBegin()
    signal raiseMove(real dy)
    signal raiseEnd()
    property bool raising: false
    // Only home takes the pull; elsewhere (All apps) a pull down is the
    // panel's own gesture.
    property bool canPull: false

    implicitHeight: Theme.u(6) + iconSize + (showLabel ? Theme.u(8) + label.implicitHeight : 0) + Theme.u(6)
    height: implicitHeight
    // Its place while it is dragged is the outline Home draws, as on
    // Android: the button itself is not shown.
    opacity: ghost ? 0 : 1

    Item {
        id: body
        anchors.fill: parent
        transformOrigin: Item.Center
        // Above the touch area so the remove badge takes its own taps.
        z: 2

        // Edit mode wiggle (EditHome board: 1.6 degrees each way, 320 and
        // 340 ms, neighbours out of step).
        SequentialAnimation on rotation {
            running: button.editing && !button.ghost && !Theme.reducedMotion && Power.screenOn
            loops: Animation.Infinite
            alwaysRunToEnd: false
            NumberAnimation { from: button.wiggleIndex % 2 ? 1.6 : -1.6; to: button.wiggleIndex % 2 ? -1.6 : 1.6; duration: button.wiggleIndex % 2 ? 340 : 320; easing.type: Easing.InOutQuad }
            NumberAnimation { from: button.wiggleIndex % 2 ? -1.6 : 1.6; to: button.wiggleIndex % 2 ? 1.6 : -1.6; duration: button.wiggleIndex % 2 ? 340 : 320; easing.type: Easing.InOutQuad }
            onRunningChanged: if (!running) body.rotation = 0
        }

        AppIcon {
            id: icon
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(6)
            size: button.iconSize
            source: button.appKey !== "" ? Apps.icon(button.appKey) : ""
            live: !button.ghost
            appKey: button.appKey
            // G4: in to 0.92 and 20% darker within a frame of the touch.
            scale: iconPress.value
            layer.enabled: iconPress.amount > 0.01
            layer.effect: MultiEffect { brightness: -0.2 * Math.min(1, iconPress.amount) }
        }
        // Notification dot (Settings > Notifications): the app has
        // notifications in the shade. In the accent, at the icon's corner.
        Rectangle {
            readonly property string key: button.appKey.replace(/\.desktop$/, "")
            visible: Style.notificationDots && !button.editing && !button.ghost
                     && Notifications.recentApps.indexOf(key) >= 0
            x: icon.x + icon.width - width * 0.75
            y: icon.y - height * 0.25
            width: Theme.u(button.dense ? 10 : 12)
            height: width
            radius: Theme.u(3.5)
            color: Theme.accent
            border.width: Theme.u(1.5)
            border.color: Qt.rgba(0, 0, 0, 0.35)
        }
        PressScale {
            id: iconPress
            depth: 0.92
            pressed: touch.pressed && !button.editing && !button.pulling && !button.raising
        }

        // Installed and not opened yet (HomeLayout.newApps): a dot before
        // the name, as Android marks new apps.
        Rectangle {
            id: newDot
            readonly property bool fresh: HomeLayout.newApps.indexOf(button.appKey) >= 0
            visible: fresh && button.showLabel && !button.editing
            width: Theme.u(6)
            height: width
            radius: width / 2
            color: Theme.accent
            anchors.verticalCenter: label.verticalCenter
            x: label.x + (label.width - Math.min(label.width, label.contentWidth)) / 2 - width - Theme.u(4)
        }

        Text {
            id: label
            visible: button.showLabel
            anchors.horizontalCenter: parent.horizontalCenter
            // Room for the new dot, the pair centred: a name that filled the
            // cell pushed the dot outside it, cut off (Authenticator).
            anchors.horizontalCenterOffset: newDot.visible ? Theme.u(5) : 0
            anchors.top: icon.bottom
            anchors.topMargin: Theme.u(8)
            width: parent.width - Theme.u(4) - (newDot.visible ? Theme.u(10) : 0)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: Apps.name(button.appKey)
            color: button.onWall ? Theme.wallText : Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(button.labelSize)
            font.weight: Theme.weight(Font.Medium)
            style: button.onWall ? Text.Raised : Text.Normal
            styleColor: Qt.rgba(0, 0, 0, 0.45)
        }

        // On the icon's top-left corner.
        RemoveBadge {
            visible: button.canRemove && !button.ghost
            size: Theme.u(24)
            x: icon.x - Theme.u(1) + Theme.u(12) - centre
            y: icon.y - Theme.u(2) + Theme.u(12) - centre
            z: 2
            onTapped: button.remove(button.appKey)
        }
    }

    MouseArea {
        id: touch
        anchors.fill: parent
        z: 1
        // Home holds 70 ms longer than other long presses, so a slow tap
        // on an icon still opens it.
        pressAndHoldInterval: Theme.holdMs + 70
        // Once held or dragging, the grid's page flicking must not take it.
        preventStealing: button.dragging || button.wasHeld || button.pulling || button.raising
        property point pressAt
        enabled: !button.ghost

        onPressed: (mouse) => {
            button.wasHeld = false
            button.dragging = false
            button.pulling = false
            button.raising = false
            pressAt = Qt.point(mouse.x, mouse.y)
        }
        onPressAndHold: {
            if (button.editing || button.pulling || button.raising) return
            button.wasHeld = true
            button.held(button)
        }
        onPositionChanged: (mouse) => {
            const moved = Math.hypot(mouse.x - pressAt.x, mouse.y - pressAt.y) > Theme.u(10)
            const scene = mapToItem(null, mouse.x, mouse.y)
            if (!button.dragging && moved && (button.editing || button.wasHeld)) {
                button.dragging = true
                button.dragStarted(button, scene)
            }
            if (button.dragging) button.dragMoved(scene)
            const down = mouse.y - pressAt.y
            const free = button.canPull && !button.pulling && !button.raising && !button.dragging
                && !button.editing && !button.wasHeld
            if (free && down > Theme.u(16) && Math.abs(mouse.x - pressAt.x) < down) {
                button.pulling = true
                button.pullBegin()
            } else if (free && -down > Theme.u(16) && Math.abs(mouse.x - pressAt.x) < -down) {
                button.raising = true
                button.raiseBegin()
            }
            if (button.pulling) button.pullMove(down - Theme.u(16))
            if (button.raising) button.raiseMove(-down - Theme.u(16))
        }
        onReleased: (mouse) => {
            const scene = mapToItem(null, mouse.x, mouse.y)
            if (button.pulling) button.pullEnd()
            else if (button.raising) button.raiseEnd()
            else if (button.dragging) button.dragEnded(scene)
            else if (!button.editing && !button.wasHeld && pressAt.y - mouse.y > Theme.u(60)) button.swipedUp()
            button.dragging = false
        }
        onCanceled: {
            if (button.pulling) button.pullEnd()
            if (button.raising) button.raiseEnd()
            button.pulling = false
            button.raising = false
            if (button.dragging) button.dragEnded(Qt.point(-1, -1))
            button.dragging = false
            button.wasHeld = false
        }
        onClicked: {
            if (button.editing || button.wasHeld || button.pulling || button.raising) return
            const p = icon.mapToItem(null, icon.width / 2, icon.height / 2)
            button.launch(button.appKey, p)
        }
    }

    property bool wasHeld: false
    property bool dragging: false
}
