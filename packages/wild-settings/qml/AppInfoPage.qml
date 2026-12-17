import QtQuick
import Wild.Ui
import WildSettings.Backend

// App info (AppInfo.dc.html). wild-settings --app-info <desktop-id>.
Page {
    id: page
    property string appId
    property var info: Apps.info(appId)
    property bool running: info.running === true

    title: qsTr("App info")
    headerStyle: "nav"
    headerTopPadding: 54

    readonly property int rev: Protection.permissionsRevision
    readonly property var resourceAllowed: ({ camera: Style.cameraAllowed, microphone: Style.microphoneAllowed, location: Style.locationAllowed })
    readonly property var valueNames: ({ allow: qsTr("Allowed"), ask: qsTr("Ask each time"), block: qsTr("Off") })

    function permValue(p, revision) {
        if (p.value && p.value.length > 0) return p.value
        const allowed = resourceAllowed[p.key]
        if (allowed === false) return qsTr("Off")
        if (p.system) return qsTr("Ask each time")
        return valueNames[Protection.appPermission(p.key, info.package || appId)]
    }

    // Stop and Uninstall change what is running and installed; look again.
    Timer {
        interval: 3000
        running: page.visible
        repeat: true
        onTriggered: page.running = Apps.running(page.appId)
    }
    Timer {
        id: recheck
        interval: 900
        onTriggered: page.running = Apps.running(page.appId)
    }

    Connections {
        target: Apps
        function onUninstalled(id, ok, message) {
            if (id !== page.info.id) return
            confirm.busy = false
            confirm.open = false
            if (ok) {
                page.back()
            } else {
                errorText.text = message.length > 0 ? message : qsTr("It could not be removed.")
            }
        }
    }

    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.u(18) + Theme.u(72)
        // Drawn in the look and shape chosen for the home screen.
        AppIcon {
            id: appIcon
            x: Theme.u(22)
            y: Theme.u(18)
            size: Theme.u(72)
            key: page.info.iconKey || ""
            source: page.info.themeIcon || ""
            tiled: !!page.info.tiled
            look: Style.homeLook
            shape: Style.homeShape
            tint: Theme.accent
        }
        Column {
            anchors.left: appIcon.right
            anchors.leftMargin: Theme.u(16)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(22)
            anchors.verticalCenter: appIcon.verticalCenter
            spacing: Theme.u(3)
            Label {
                width: parent.width
                text: page.info.name || page.appId
                size: Theme.typeAppTitle
                weight: 600
                tracking: -0.01
                elide: Text.ElideRight
            }
            Row {
                spacing: Theme.u(5)
                Icon {
                    visible: page.info.trusted === true
                    anchors.verticalCenter: parent.verticalCenter
                    name: "shield"
                    size: 14
                    color: Theme.shield
                }
                Label {
                    text: {
                        const v = page.info.version && page.info.version.length > 0 ? qsTr("version %1").arg(page.info.version) : ""
                        const s = page.info.source || ""
                        return s.length > 0 && v.length > 0 ? s + " · " + v : s + v
                    }
                    size: 13
                    weight: 600
                    color: page.info.trusted === true ? Theme.textTrust : Theme.textSecondary
                }
            }
        }
    }

    Gap { size: 18 }

    Row {
        id: actions
        x: Theme.u(16)
        width: parent.width - 2 * x
        spacing: Theme.u(8)
        readonly property real tile: (width - 2 * spacing) / 3
        ActionTile {
            width: actions.tile
            icon: "open"
            text: qsTr("Open")
            onClicked: { Apps.open(page.appId); recheck.restart() }
        }
        ActionTile {
            width: actions.tile
            icon: "stop"
            text: qsTr("Stop")
            enabled: page.running
            onClicked: { Apps.stop(page.appId); recheck.restart() }
        }
        ActionTile {
            width: actions.tile
            icon: "trash"
            text: qsTr("Uninstall")
            destructive: true
            enabled: page.info.removable === true
            onClicked: { errorText.text = ""; confirm.open = true }
        }
    }

    Label {
        id: errorText
        visible: text.length > 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("What it can use") }
    Gap { size: 6 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.info.permissions || []
            delegate: ListRow {
                required property var modelData
                readonly property bool changeable: modelData.portal === true && page.info.sandboxed === true
                    && page.resourceAllowed[modelData.key] === true
                iconStyle: "plain"
                icon: modelData.icon
                title: modelData.title
                titleWeight: 400
                value: page.permValue(modelData, page.rev)
                chevron: changeable
                interactive: changeable
                onClicked: {
                    const key = modelData.key
                    const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                        title: modelData.title,
                        current: Protection.appPermission(key, page.info.package),
                        options: [
                            { value: "allow", label: qsTr("Allowed") },
                            { value: "ask", label: qsTr("Ask each time") },
                            { value: "block", label: qsTr("Off") }
                        ]
                    })
                    p.picked.connect((v) => Protection.setAppPermission(key, page.info.package, v))
                }
            }
        }
    }

    Label {
        visible: page.info.sandboxed === false
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: qsTr("This app is part of the system and is not sandboxed. Camera, microphone and location still follow the switches in Privacy and security.")
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    // Per-app notifications, the same notifications.conf "blocked" list as
    // Settings > Notifications (docs/settings-keys.md). Long-pressing a
    // notification in the shell opens this page.
    IniFile { id: notifyConf; name: "notifications" }
    readonly property bool notifyAllowed: notifyConf.revision >= 0 && notifyConf.listValue("blocked").indexOf(page.appId) < 0
    function setNotify(on) {
        const list = notifyConf.listValue("blocked").filter(b => b !== page.appId)
        if (!on) list.push(page.appId)
        notifyConf.setValue("blocked", list)
    }

    Gap { size: 18 }
    SectionHeader { x: Theme.u(22); text: qsTr("Notifications") }
    Gap { size: 6 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            objectName: "appinfo-notifications"
            iconStyle: "plain"; icon: "bell"; titleWeight: 400; chevron: false
            title: qsTr("Show notifications")
            subtitle: Sys.shellCan("notificationBlocking") ? "" : qsTr("Saved. The shell does not apply this yet.")
            onClicked: page.setNotify(!page.notifyAllowed)
            Switch { checked: page.notifyAllowed; onToggled: (c) => page.setNotify(c) }
        }
        ListRow {
            iconStyle: "plain"; icon: "restart"; titleWeight: 400
            title: qsTr("Notification history")
            onClicked: page.pageStack.push(Qt.resolvedUrl("NotificationHistoryPage.qml"))
        }
        ListRow {
            visible: Apps.candidates("messages").some(a => a.id === page.appId)
            iconStyle: "plain"; icon: "person"; titleWeight: 400
            title: qsTr("Priority conversations")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ConversationsPage.qml"))
        }
        ListRow {
            iconStyle: "plain"; icon: "moon"; titleWeight: 400
            title: qsTr("Do not disturb")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ModesPage.qml"))
        }
    }

    // Store apps (wild-apps bundles, D102): whether the app may run in the
    // background, and the folders the person gave it for good.
    readonly property bool storeApp: Sys.exists(Sys.dataDir() + "/wildos/apps/" + page.appId)
    property var background: null
    property var grants: []
    property string removingGrant: ""
    function readBundle() {
        if (!storeApp) return
        Sys.start("wild-apps", ["background", "--list"], r => {
            let list = []
            try { list = JSON.parse(r.out) } catch (e) {}
            page.background = list.find(b => b.id === page.appId) || null
        })
        Sys.start("wild-apps", ["grants", page.appId], r => {
            try { page.grants = JSON.parse(r.out) } catch (e) { page.grants = [] }
        })
    }
    Component.onCompleted: readBundle()

    Gap { size: 18; visible: page.storeApp && (page.background !== null || page.grants.length > 0) }
    SectionHeader {
        visible: page.storeApp && (page.background !== null || page.grants.length > 0)
        x: Theme.u(22)
        text: qsTr("In the background and your folders")
    }
    Gap { size: 6; visible: page.storeApp && (page.background !== null || page.grants.length > 0) }

    ListGroup {
        visible: page.storeApp && (page.background !== null || page.grants.length > 0)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            objectName: "appinfo-background"
            visible: page.background !== null
            iconStyle: "plain"; icon: "timer"; titleWeight: 400; chevron: false
            title: qsTr("Run in the background")
            subtitle: page.background ? (page.background.reason || "") : ""
            onClicked: bgSwitch.toggled(!bgSwitch.checked)
            Switch {
                id: bgSwitch
                checked: page.background !== null && page.background.allowed
                onToggled: (c) => Sys.start("wild-apps", ["background", page.appId, c ? "on" : "off"], () => page.readBundle())
            }
        }
        Repeater {
            model: page.grants
            delegate: ListRow {
                required property string modelData
                iconStyle: "plain"; icon: "folder"; titleWeight: 400; chevron: false
                title: modelData.replace(Sys.home(), "~")
                subtitle: qsTr("Can open this folder")
                onClicked: page.removingGrant = modelData
                Label { text: qsTr("Remove"); size: 15; weight: 600; color: Theme.textDestructive }
            }
        }
    }

    Gap { size: 18 }
    SectionHeader { x: Theme.u(22); text: qsTr("Behaviour") }
    Gap { size: 6 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            iconStyle: "plain"; icon: "timer"; titleWeight: 400; chevron: false; interactive: false
            title: qsTr("Status")
            value: page.running ? qsTr("Running") : qsTr("Not running")
        }
        ListRow {
            iconStyle: "plain"; icon: "storage"; titleWeight: 400; chevron: false; interactive: false
            title: qsTr("Storage")
            value: page.info.size && page.info.size.length > 0 ? page.info.size : qsTr("Unknown")
        }
        ListRow {
            iconStyle: "plain"; icon: "download"; titleWeight: 400; chevron: false; interactive: false
            title: qsTr("Installed from")
            value: page.info.sandboxed ? qsTr("Store") : (page.info.package || qsTr("Unknown"))
        }
    }

    overlay: [
        ConfirmSheet {
            id: confirm
            title: qsTr("Uninstall %1?").arg(page.info.name || "")
            body: qsTr("The app is removed from this phone. Files you made with it stay.")
            confirmText: qsTr("Uninstall")
            onConfirmed: { busy = true; Apps.uninstall(page.appId) }
        },
        ConfirmSheet {
            open: page.removingGrant.length > 0
            title: qsTr("Stop %1 opening this folder?").arg(page.info.name || "")
            body: page.removingGrant.replace(Sys.home(), "~")
            confirmText: qsTr("Remove")
            onConfirmed: Sys.start("wild-apps", ["grants", page.appId, "--remove", page.removingGrant], () => {
                page.removingGrant = ""
                page.readBundle()
            })
            onCancelled: page.removingGrant = ""
        }
    ]
}
