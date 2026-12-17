import QtQuick

// The share sheet from the Share board: what is being shared, people,
// apps, "Remove location and camera details", then Copy, Save to Files and
// Print. It only draws and reports taps; the app does the sharing, and must
// strip metadata whenever stripMetadata is on.
//
// Fill the parent (it draws its own scrim). people: [{ name, tone }],
// apps: [{ name, icon }] where icon is an image url.
Item {
    id: share
    property bool open: false
    property string title
    property string subtitle
    property url thumbnail
    property var people: []
    property var apps: []
    property bool stripMetadata: true
    signal closed()
    signal personPicked(int index)
    signal appPicked(int index)
    signal stripToggled(bool on)
    signal copyPicked()
    signal saveToFilesPicked()
    signal printPicked()

    visible: open || scrim.opacity > 0
    Accessible.role: Accessible.Dialog
    Accessible.name: title

    readonly property string copyIcon: "M11 9h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-8a2 2 0 0 1-2-2v-8a2 2 0 0 1 2-2zM5 15V5a2 2 0 0 1 2-2h10"
    readonly property string printIcon: "M6 9V3h12v6M6 18H4a2 2 0 0 1-2-2v-5a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v5a2 2 0 0 1-2 2h-2M7 14h10a1 1 0 0 1 1 1v6a1 1 0 0 1-1 1h-10a1 1 0 0 1-1-1v-6a1 1 0 0 1 1-1z"

    Keys.onEscapePressed: share.closed()

    // The board dims what is behind to half brightness.
    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#000000"
        opacity: share.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        MouseArea {
            anchors.fill: parent
            enabled: share.open
            onClicked: share.closed()
        }
    }

    Rectangle {
        id: card
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(8)
        y: parent.height - height - Theme.u(8) + drag.offset + (share.open ? 0 : Theme.u(40))
        height: column.height + Theme.u(12) + Theme.u(Theme.bottomInset > 0 ? 27 : 10)
        radius: Theme.u(22)
        color: Theme.sheetCard
        opacity: share.open ? 1 : 0
        // m-rise on the board: 600 ms up 40 points and in, on the curve.
        Behavior on y {
            enabled: (!drag.active) && !Theme.reducedMotion
            SpringAnimation { spring: Theme.qtPanel.spring; damping: Theme.qtPanel.damping; epsilon: 0.25 }
        }
        Behavior on opacity { NumberAnimation { duration: Theme.ms(600); easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }

        // Swallow taps so they do not reach the scrim.
        MouseArea { anchors.fill: parent }

        Column {
            id: column
            x: Theme.u(16)
            y: Theme.u(12)
            width: parent.width - 2 * x

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(40)
                height: Theme.u(5)
                radius: Theme.u(3)
                color: Theme.skeleton
            }

            Item {
                id: head
                width: parent.width
                height: Theme.u(14 + 52 + 14)

                Rectangle {
                    id: thumbFrame
                    x: Theme.u(4)
                    y: Theme.u(14)
                    width: Theme.u(52)
                    height: width
                    radius: Theme.u(10)
                    color: Theme.surface2
                    RoundedImage {
                        anchors.fill: parent
                        source: share.thumbnail
                        radius: parent.radius
                    }
                }

                Column {
                    anchors.left: thumbFrame.right
                    anchors.leftMargin: Theme.u(12)
                    anchors.right: closeButton.left
                    anchors.rightMargin: Theme.u(12)
                    anchors.verticalCenter: thumbFrame.verticalCenter
                    Label {
                        width: parent.width
                        text: share.title
                        size: 17
                        weight: 600
                        elide: Text.ElideRight
                    }
                    Label {
                        width: parent.width
                        text: share.subtitle
                        size: 14
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                        visible: text.length > 0
                    }
                }

                Rectangle {
                    id: closeButton
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(4)
                    anchors.verticalCenter: thumbFrame.verticalCenter
                    width: Theme.u(36)
                    height: width
                    radius: Theme.cornerFor(width)
                    color: Theme.surface3
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Close")
                    Icon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 16
                        }
                    Pressable {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(4)
                        radius: width / 2
                        onClicked: share.closed()
                    }
                }

                // Drag the top of the sheet down to close it.
                MouseArea {
                    id: drag
                    property real startY: 0
                    property real offset: 0
                    property bool active: false
                    anchors.left: parent.left
                    anchors.right: closeButton.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.topMargin: -Theme.u(12)
                    preventStealing: true
                    onPressed: (m) => { startY = mapToItem(share, m.x, m.y).y; active = true }
                    onPositionChanged: (m) => { offset = Math.max(0, mapToItem(share, m.x, m.y).y - startY) }
                    onReleased: {
                        active = false
                        if (offset > Theme.u(90)) share.closed()
                        offset = 0
                    }
                    onCanceled: { active = false; offset = 0 }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.divider
            }

            Item {
                width: 1
                height: Theme.u(16)
            }

            // People, then apps. Four slots across; fewer keep the same spacing.
            Repeater {
                model: [share.people, share.apps]
                delegate: Row {
                    id: targetRow
                    required property var modelData
                    required property int index
                    readonly property bool isPeople: index === 0
                    visible: modelData.length > 0
                    width: column.width
                    height: visible ? Theme.u(58 + 6) + nameMetrics.height + Theme.u(isPeople ? 14 : 16) : 0
                    spacing: (width - 4 * Theme.u(70)) / 3

                    Repeater {
                        model: targetRow.modelData.slice(0, 4)
                        delegate: Item {
                            id: target
                            required property var modelData
                            required property int index
                            width: Theme.u(70)
                            height: targetRow.height
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.name

                            Avatar {
                                visible: targetRow.isPeople
                                anchors.horizontalCenter: parent.horizontalCenter
                                name: target.modelData.name
                                tone: target.modelData.tone !== undefined ? target.modelData.tone : -1
                                size: 58
                                textSize: 23
                            }
                            Image {
                                visible: !targetRow.isPeople
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: Theme.u(1)
                                width: Theme.u(56)
                                height: width
                                sourceSize: Qt.size(width * 2, height * 2)
                                source: targetRow.isPeople ? "" : target.modelData.icon
                            }
                            Label {
                                y: Theme.u(58 + 6)
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: target.modelData.name
                                size: 13
                                elide: Text.ElideRight
                            }
                            Pressable {
                                anchors.fill: parent
                                anchors.bottomMargin: Theme.u(10)
                                feedback: false
                                onClicked: targetRow.isPeople ? share.personPicked(target.index) : share.appPicked(target.index)
                            }
                        }
                    }
                }
            }

            Label {
                id: nameMetrics
                visible: false
                text: "Ag"
                size: 13
            }

            Rectangle {
                width: parent.width
                height: Math.max(Theme.u(62), stripText.height + Theme.u(6))
                radius: Theme.u(22)
                color: Theme.surface2
                Accessible.role: Accessible.CheckBox
                Accessible.name: stripTitle.text
                Accessible.checked: share.stripMetadata

                Column {
                    id: stripText
                    x: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - x - Theme.u(16) - stripSwitch.width - Theme.u(12)
                    spacing: Theme.u(1)
                    Label {
                        id: stripTitle
                        width: parent.width
                        text: qsTr("Remove location and camera details")
                        size: 16
                        weight: 500
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        width: parent.width
                        text: share.stripMetadata ? qsTr("On for everything you share") : qsTr("Off. Shared photos keep where and how they were taken")
                        size: 13
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
                Switch {
                    id: stripSwitch
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    checked: share.stripMetadata
                    onToggled: (on) => share.stripToggled(on)
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.rightMargin: stripSwitch.width + Theme.u(16)
                    onClicked: share.stripToggled(!share.stripMetadata)
                }
            }

            Item { width: 1; height: Theme.u(10) }

            Rectangle {
                width: parent.width
                height: actions.height
                radius: Theme.u(22)
                color: Theme.surface2

                Column {
                    id: actions
                    width: parent.width
                    Repeater {
                        model: [
                            { text: qsTr("Copy"), path: share.copyIcon },
                            { text: qsTr("Save to Files"), path: Icons.download },
                            { text: qsTr("Print"), path: share.printIcon }
                        ]
                        delegate: Item {
                            id: action
                            required property var modelData
                            required property int index
                            width: actions.width
                            height: Theme.u(54)
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.text
                            Rectangle {
                                visible: action.index > 0
                                x: Theme.u(16)
                                width: parent.width - 2 * x
                                height: 1
                                color: Theme.divider
                            }
                            Label {
                                x: Theme.u(16)
                                anchors.verticalCenter: parent.verticalCenter
                                text: action.modelData.text
                                size: 16
                            }
                            Icon {
                                anchors.right: parent.right
                                anchors.rightMargin: Theme.u(16)
                                anchors.verticalCenter: parent.verticalCenter
                                path: action.modelData.path
                                size: 22
                                opacity: 0.8
                            }
                            Pressable {
                                anchors.fill: parent
                                radius: Theme.u(22)
                                onClicked: {
                                    if (action.index === 0) share.copyPicked()
                                    else if (action.index === 1) share.saveToFilesPicked()
                                    else share.printPicked()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
