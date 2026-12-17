import QtQuick
import Wild.Ui
import WildSettings.Backend

// Settings > Computer ("Phone · Settings > Computer" board): the paired
// Wild OS PC, Lock computer and Send files, and a switch for every feature
// the link carries. The switches are the daemon's (org.wildos.Link
// SetFeature), so the computer stops getting a feature the moment it is
// turned off here. Pairing opens the code sheet ("Phone · Pairing").
Page {
    id: page
    objectName: "computer-page"
    title: qsTr("Computer")

    Component.onCompleted: Link.refresh()
    Component.onDestruction: if (pairSheet.open) Link.stopPairing()

    readonly property var pc: Link.computer
    readonly property bool paired: Link.paired
    readonly property bool connected: paired && pc.reachable === true

    function statusText() {
        if (!page.connected) return qsTr("Not connected")
        return pc.presence === "away" ? qsTr("Away") : qsTr("Nearby")
    }

    // A feature switch: one or more of the daemon's feature names.
    function on(features) {
        const switches = page.pc.enabled || {}
        return features.every(f => switches[f] === true)
    }
    function set(features, value) { features.forEach(f => Link.setFeature(f, value)) }

    readonly property var groups: [
        { title: qsTr("Share with this computer"), rows: [
            { id: "notif", title: qsTr("Notifications"), features: ["notifications"], icon: Icons.bell },
            { id: "calls", title: qsTr("Calls and texts"), features: ["telephony", "sms"],
              icon: "M21 12a8 8 0 0 1-11.6 7.1L4 20l1-4.6A8 8 0 1 1 21 12z" },
            { id: "clip", title: qsTr("Clipboard"), features: ["clipboard"], icon: "M9 4h6v3H9zM7 5H5v16h14V5h-2" },
            { id: "files", title: qsTr("Photos and files"), features: ["share"], icon: Icons.folder },
            { id: "hotspot", title: qsTr("Instant hotspot"), features: ["hotspot"],
              icon: "M12 12h.01M8.5 15.5a5 5 0 0 1 0-7M15.5 8.5a5 5 0 0 1 0 7M5.6 18.4a9 9 0 0 1 0-12.8M18.4 5.6a9 9 0 0 1 0 12.8" },
            { id: "camera", title: qsTr("Camera"), features: ["camera"], icon: "M23 7l-7 5 7 5V7zM1 5h15v14H1z" },
            { id: "screen", title: qsTr("Show my screen on the computer"), features: ["screen"],
              icon: "M7 2h10v20H7zM11 18h2" }
        ] },
        { title: qsTr("Security"), rows: [
            { id: "approve", title: qsTr("Approve requests"), features: ["approve"],
              icon: "M12 11v3a8 8 0 0 1-1.5 4.7M8 9.5a4 4 0 0 1 8 0V12M5 12V9.5a7 7 0 0 1 12.7-4M19 9.5V13a12 12 0 0 1-.6 3.8M15.5 16a14 14 0 0 1-1 3.5M8.3 15a9 9 0 0 1-1.6 3.6" },
            { id: "away", title: qsTr("Lock it when I leave"), features: ["presence"], icon: Icons.lock },
            { id: "duress", title: qsTr("Linked duress PIN"), features: ["duress"], icon: Icons.shield }
        ] },
        { title: qsTr("Continuity"), rows: [
            { id: "cont", title: qsTr("Continue on computer"), features: ["handoff"], icon: "M3 5h12v10H3zM18 9h3v10h-9v-3" },
            { id: "apps", title: qsTr("Open my apps there"), features: ["appstream"], icon: "M3 4h18v16H3zM3 9h18" },
            { id: "live", title: qsTr("Live activities"), features: ["live"], icon: "M3 12h4l3-7 4 14 3-7h4" }
        ] }
    ]

    // Lock computer and Send files report here for a moment.
    property string flash
    Timer { id: flashTimer; interval: 4000; onTriggered: page.flash = "" }
    Connections {
        target: Link
        function onMessage(text) { page.flash = text; flashTimer.restart() }
    }

    Gap { size: 4 }

    Rectangle {
        objectName: "computer-card"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: Theme.u(80)
        radius: Theme.u(16)
        color: Theme.card

        Icon {
            id: pcGlyph
            x: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            path: Icons.desktop
            size: 40
            strokeWidth: 1.4
            color: Theme.textSecondary
        }
        Column {
            anchors.left: pcGlyph.right
            anchors.leftMargin: Theme.u(14)
            anchors.right: actions.left
            anchors.rightMargin: Theme.u(10)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(3)
            Label {
                width: parent.width
                text: page.paired ? page.pc.name : qsTr("No computer")
                size: 17
                weight: 600
                elide: Text.ElideRight
            }
            Row {
                spacing: Theme.u(6)
                Rectangle {
                    visible: page.paired
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(8)
                    height: width
                    radius: Theme.u(2)
                    color: page.connected && page.pc.presence !== "away" ? Theme.accent : Theme.textSecondary
                }
                Label {
                    text: page.paired ? page.statusText() : !Link.available ? qsTr("The phone link is not installed") : qsTr("Not paired")
                    size: 14
                    color: Theme.textSecondary
                }
            }
        }
        Row {
            id: actions
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(16)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(8)
            visible: page.paired
            Repeater {
                model: [
                    { name: "lock", label: qsTr("Lock computer"), path: Icons.lock },
                    { name: "send", label: qsTr("Send files"), path: "M12 16V4M7 9l5-5 5 5M4 20h16" }
                ]
                Rectangle {
                    required property var modelData
                    objectName: "computer-" + modelData.name
                    width: Theme.u(44)
                    height: width
                    radius: Theme.u(Theme.shapeRadius(44))
                    color: Theme.surface3
                    opacity: page.connected ? 1 : 0.4
                    scale: press.pressed ? Theme.pressScale : 1
                    Behavior on scale { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtBounce.spring; damping: Theme.qtBounce.damping; epsilon: 0.001 } }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.label
                    Icon {
                        anchors.centerIn: parent
                        path: parent.modelData.path
                        size: 20
                    }
                    Pressable {
                        id: press
                        anchors.fill: parent
                        radius: parent.radius
                        enabled: page.connected
                        onClicked: parent.modelData.name === "lock" ? Link.lockComputer()
                                 : page.pageStack.push(Qt.resolvedUrl("SendFilesPage.qml"))
                    }
                }
            }
        }
    }

    Note {
        visible: page.flash.length > 0
        text: page.flash
    }

    Gap { size: 16; visible: !page.paired }

    Button {
        objectName: "computer-pair"
        visible: !page.paired && Link.available
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        text: qsTr("Pair with a computer")
        onClicked: Link.startPairing()
    }

    Note {
        visible: !page.paired
        text: Link.available
            ? qsTr("The phone finds the computer over Bluetooth and Wi-Fi, or a cable if there is no Wi-Fi. The pairing stays between the two, with no account and nothing online.")
            : qsTr("This phone has no phone link service yet.")
    }

    // Only the switches this build of the daemon has.
    function shown(rows) {
        return Link.features.length === 0 ? rows : rows.filter(r => r.features.every(f => Link.features.indexOf(f) >= 0))
    }

    Repeater {
        model: page.paired ? page.groups.filter(g => page.shown(g.rows).length > 0) : []
        Column {
            required property var modelData
            width: parent.width
            Heading { text: modelData.title }
            Group {
                Repeater {
                    model: page.shown(modelData.rows)
                    ListRow {
                        required property var modelData
                        objectName: "computer-row-" + modelData.id
                        iconPath: modelData.icon
                        title: modelData.title
                        chevron: false
                        minHeight: 56
                        onClicked: page.set(modelData.features, !page.on(modelData.features))
                        Switch {
                            checked: page.on(modelData.features)
                            onToggled: (c) => page.set(modelData.features, c)
                        }
                    }
                }
            }
        }
    }

    Gap { size: 24; visible: page.paired }

    Group {
        visible: page.paired
        ListRow {
            objectName: "computer-unpair"
            title: qsTr("Unpair")
            titleColor: Theme.textDestructive
            chevron: false
            onClicked: unpairSheet.open = true
        }
    }

    Gap { size: 24 }

    overlay: [
        ConfirmSheet {
            id: unpairSheet
            open: false
            title: qsTr("Unpair %1?").arg(page.pc.name || "")
            body: qsTr("The keys are deleted on both. To link them again, pair again.")
            confirmText: qsTr("Unpair")
            destructive: true
            onConfirmed: { open = false; Link.unpair() }
            onCancelled: open = false
        },
        PairSheet {
            id: pairSheet
            anchors.fill: parent
        }
    ]
}
