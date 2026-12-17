import QtQuick
import Wild.Ui
import WildSettings.Backend

// Wi-Fi ("Wi-Fi" board): the switch, then the networks in range with a
// spinner beside "Networks" while it looks. Each network shows its signal
// fan, a spinner while joining, a tick when joined, a padlock when secured,
// and an info button for its details. Tapping a network joins it: a saved
// or open one at once, a secured one through the password sheet.
Page {
    id: page
    title: qsTr("Wi-Fi")

    Component.onCompleted: if (Network.wifiEnabled) Network.scan()

    function join(n) {
        if (n.active) {
            details(n.ssid)
        } else if (n.saved || !n.secure) {
            Network.connectTo(n.ssid, "")
        } else {
            pageStack.push(Qt.resolvedUrl("WifiJoinPage.qml"), { ssid: n.ssid, security: n.security || "psk", wpa3: !!n.wpa3 })
        }
    }
    function details(ssid) {
        pageStack.push(Qt.resolvedUrl("WifiNetworkPage.qml"), { ssid: ssid })
    }

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Wi-Fi")
            chevron: false
            interactive: false
            Switch {
                checked: Network.wifiEnabled
                onToggled: (on) => {
                    Network.setWifiEnabled(on)
                    if (on) Network.scan()
                }
            }
        }
    }

    Item {
        visible: Network.wifiAvailable && Network.wifiEnabled
        width: parent.width
        height: Theme.u(20 + 18 + 8)
        Row {
            x: Theme.u(22)
            y: Theme.u(20)
            spacing: Theme.u(8)
            SectionHeader { text: qsTr("Networks") }
            Spinner {
                anchors.verticalCenter: parent.verticalCenter
                size: Theme.u(16)
                color: Theme.textPrimary
                running: Network.scanning || Network.connectingSsid !== ""
            }
        }
        // Look again without leaving the page.
        Icon {
            visible: !Network.scanning
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(24)
            y: Theme.u(20)
            name: "restart"
            size: 18
            opacity: 0.7
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Look again")
            TapHandler { onTapped: Network.scan() }
        }
    }

    // The networks as the Wi-Fi board draws them: a slab each, 3 points
    // apart, the group's outer corners 16. A join shows on its own row: the
    // stage under the name and an accent line sliding along the bottom,
    // then Connected with the tick, or what went wrong in soft red.
    Column {
        id: nets
        visible: Network.wifiAvailable && Network.wifiEnabled && Network.networks.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        spacing: Theme.u(3)
        Repeater {
            model: Network.networks
            Rectangle {
                id: net
                required property var modelData
                required property int index
                readonly property bool joining: Network.connectingSsid === modelData.ssid
                readonly property bool failed: !joining && Network.failedSsid === modelData.ssid
                readonly property bool connected: modelData.active && !joining
                readonly property string status: joining ? (Network.connectStage === 2 ? qsTr("Getting IP address…") : qsTr("Connecting…"))
                    : failed ? Network.failedMessage
                    : connected ? qsTr("Connected") : ""
                width: nets.width
                height: Math.max(Theme.u(56), names.implicitHeight + Theme.u(16))
                color: rowTap.pressed ? Qt.tint(Theme.card, Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.04)) : Theme.card
                topLeftRadius: Theme.u(index === 0 ? 16 : 4)
                topRightRadius: Theme.u(index === 0 ? 16 : 4)
                bottomLeftRadius: Theme.u(index === Network.networks.length - 1 ? 16 : 4)
                bottomRightRadius: Theme.u(index === Network.networks.length - 1 ? 16 : 4)
                clip: true

                Rectangle {
                    id: sweep
                    visible: net.joining
                    y: parent.height - height
                    width: parent.width * 0.4
                    height: Theme.u(2)
                    radius: Theme.u(1)
                    color: Theme.accent
                    NumberAnimation on x {
                        running: net.joining
                        loops: Animation.Infinite
                        from: -net.width * 0.4
                        to: net.width
                        duration: 1100
                        easing.type: Easing.InOutQuad
                    }
                }

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.u(16)
                    anchors.right: info.left
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.u(14)
                    WifiFan {
                        anchors.verticalCenter: parent.verticalCenter
                        size: Theme.u(16)
                        strength: net.modelData.strength
                    }
                    Column {
                        id: names
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - Theme.u(20 + 14) - trail.width - Theme.u(14)
                        spacing: Theme.u(2)
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: net.modelData.ssid
                            color: Theme.textPrimary
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.fs(16)
                            font.weight: Theme.weight(Font.Medium)
                        }
                        Text {
                            visible: net.status !== ""
                            width: parent.width
                            elide: Text.ElideRight
                            text: net.status
                            color: net.failed ? "#ff8f8f" : net.joining ? Theme.accent : Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g, Theme.textSecondary.b, 0.62)
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.fs(13)
                        }
                    }
                    Row {
                        id: trail
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.u(8)
                        Icon {
                            visible: net.connected
                            anchors.verticalCenter: parent.verticalCenter
                            name: "check"
                            size: 18
                            color: Theme.accent
                        }
                        Icon {
                            visible: net.modelData.secure
                            anchors.verticalCenter: parent.verticalCenter
                            name: "lock"
                            size: 15
                            opacity: 0.75
                        }
                    }
                }
                TapHandler {
                    id: rowTap
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: page.join(net.modelData)
                }
                Item {
                    id: info
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(12)
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.u(40)
                    height: width
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Details for %1").arg(net.modelData.ssid)
                    Icon {
                        anchors.centerIn: parent
                        name: "info"
                        size: 20
                        opacity: 0.75
                    }
                    TapHandler { onTapped: page.details(net.modelData.ssid) }
                }
            }
        }
    }

    Gap { size: 20 }

    ListGroup {
        visible: Network.wifiAvailable && Network.wifiEnabled
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            title: qsTr("Add network")
            onClicked: pageStack.push(Qt.resolvedUrl("WifiJoinPage.qml"), { ssid: "", hidden: true })
        }
    }

    Label {
        visible: Network.error !== ""
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(12)
        text: Network.error
        size: 14
        color: "#ff9f8f"
        wrapMode: Text.WordWrap
    }

    Gap { size: 24 }
}
