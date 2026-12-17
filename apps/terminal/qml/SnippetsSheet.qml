import QtQuick
import Wild.Ui

// The Snippets board: saved commands, searched by name or by what they
// run. A tap sends one to this session, or to every open session with the
// switch on, and says where it went.
Item {
    id: sheet
    property bool open: false
    signal run(string command)
    signal add()

    anchors.fill: parent
    visible: open || scrim.opacity > 0
    z: 40

    function show() {
        search.text = ""
        sent.shown = false
        open = true
    }
    function sentTo(name) {
        sent.text = name
        sent.shown = true
        sentTimer.restart()
    }

    readonly property bool takesBack: open
    onTakesBackChanged: takesBack ? BackHandlers.add(sheet, () => { sheet.open = false }) : BackHandlers.remove(sheet)
    Component.onDestruction: BackHandlers.remove(sheet)

    readonly property var shown: {
        const q = search.text.trim().toLowerCase()
        const all = []
        for (let i = 0; i < app.snippets.length; ++i) {
            const s = app.snippets[i]
            if (q.length === 0 || s.title.toLowerCase().indexOf(q) >= 0 || s.command.toLowerCase().indexOf(q) >= 0)
                all.push({ index: i, title: s.title, command: s.command })
        }
        return all
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.55)
        opacity: sheet.open ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.ms(250) } }
        MouseArea {
            anchors.fill: parent
            enabled: sheet.open
            onClicked: sheet.open = false
        }
    }

    Rectangle {
        id: panel
        anchors.left: parent.left
        anchors.right: parent.right
        height: parent.height - Theme.u(250)
        y: sheet.open ? parent.height - height : parent.height + Theme.u(40)
        opacity: sheet.open ? 1 : 0
        Behavior on y { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtPanel.spring; damping: Theme.qtPanel.damping; epsilon: 0.25 } }
        Behavior on opacity { NumberAnimation { duration: Theme.ms(320) } }
        color: TermColours.panel
        topLeftRadius: Theme.u(24)
        topRightRadius: Theme.u(24)
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Snippets")

        MouseArea { anchors.fill: parent }

        Column {
            id: head
            x: Theme.u(16)
            y: Theme.u(10)
            width: parent.width - Theme.u(32)
            spacing: Theme.u(12)

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.u(36)
                height: Theme.u(4)
                radius: height / 2
                color: TermColours.soft(0.25)
            }
            Item {
                width: parent.width
                height: Theme.u(40)
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Snippets")
                    size: 20
                    weight: 600
                }
                IconButton {
                    anchors.right: parent.right
                    icon: "close"
                    iconSize: 18
                    Accessible.name: qsTr("Close")
                    onClicked: sheet.open = false
                }
            }
            Rectangle {
                width: parent.width
                height: Theme.u(48)
                radius: Theme.u(14)
                color: TermColours.tile
                Icon {
                    id: glass
                    x: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    size: 20
                    strokeWidth: 1.8
                    color: TermColours.soft(0.6)
                }
                TextInput {
                    id: search
                    anchors.left: glass.right
                    anchors.leftMargin: Theme.u(12)
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(16)
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.textPrimary
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.fs(16)
                    selectionColor: Theme.selection
                    clip: true
                    inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                    Accessible.name: qsTr("Search snippets")
                    TextSelection { input: search }
                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: search.text.length === 0
                        text: qsTr("Search snippets")
                        size: 16
                        color: TermColours.soft(0.6)
                    }
                }
            }
        }

        Flickable {
            id: list
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.u(16)
            anchors.rightMargin: Theme.u(16)
            anchors.top: head.bottom
            anchors.topMargin: Theme.u(12)
            anchors.bottom: foot.top
            anchors.bottomMargin: Theme.u(12)
            contentHeight: rows.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: rows
                width: list.width
                spacing: Theme.u(3)
                Repeater {
                    model: sheet.shown
                    Rectangle {
                        id: snippet
                        required property var modelData
                        required property int index
                        width: rows.width
                        height: col.implicitHeight + Theme.u(24)
                        color: TermColours.tile
                        topLeftRadius: Theme.u(index === 0 ? 16 : 4)
                        topRightRadius: Theme.u(index === 0 ? 16 : 4)
                        bottomLeftRadius: Theme.u(4)
                        bottomRightRadius: Theme.u(4)
                        Column {
                            id: col
                            x: Theme.u(16)
                            y: Theme.u(12)
                            width: parent.width - Theme.u(32)
                            spacing: Theme.u(4)
                            Label {
                                width: parent.width
                                text: snippet.modelData.title
                                size: 16
                                weight: 500
                                elide: Text.ElideRight
                            }
                            Label {
                                width: parent.width
                                text: snippet.modelData.command
                                size: 12
                                font.family: Prefs.mono
                                color: TermColours.soft(0.62)
                                elide: Text.ElideRight
                            }
                        }
                        Pressable {
                            anchors.fill: parent
                            radius: Theme.u(4)
                            onClicked: sheet.run(snippet.modelData.command)
                            onPressAndHold: {
                                remove.index = snippet.modelData.index
                                remove.title = qsTr("Delete %1?").arg(snippet.modelData.title)
                                remove.open = true
                            }
                        }
                    }
                }
                Rectangle {
                    width: rows.width
                    height: Theme.u(54)
                    color: TermColours.tile
                    topLeftRadius: Theme.u(sheet.shown.length === 0 ? 16 : 4)
                    topRightRadius: Theme.u(sheet.shown.length === 0 ? 16 : 4)
                    bottomLeftRadius: Theme.u(16)
                    bottomRightRadius: Theme.u(16)
                    Row {
                        x: Theme.u(16)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.u(14)
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "plus"
                            size: 20
                            strokeWidth: 1.8
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Add a snippet")
                            size: 16
                            weight: 500
                        }
                    }
                    Pressable {
                        anchors.fill: parent
                        radius: Theme.u(4)
                        onClicked: sheet.add()
                    }
                }
            }
        }

        Column {
            id: foot
            x: Theme.u(16)
            width: parent.width - Theme.u(32)
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.u(30) + Theme.bottomInset
            spacing: Theme.u(12)

            Rectangle {
                id: sent
                property string text
                property bool shown: false
                width: parent.width
                height: shown ? Theme.u(44) : 0
                visible: shown
                radius: Theme.u(12)
                color: Qt.rgba(95 / 255, 211 / 255, 154 / 255, 0.16)
                Accessible.role: Accessible.AlertMessage
                Label {
                    anchors.centerIn: parent
                    text: qsTr("Sent to %1").arg(sent.text)
                    size: 14
                    weight: 600
                    color: TermColours.sentInk
                }
                Timer {
                    id: sentTimer
                    interval: 1600
                    onTriggered: sent.shown = false
                }
            }
            Item {
                width: parent.width
                height: Theme.u(32)
                Label {
                    x: Theme.u(4)
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Run in all open sessions")
                    size: 15
                }
                Switch {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.u(4)
                    anchors.verticalCenter: parent.verticalCenter
                    checked: Prefs.runInAll
                    onToggled: (on) => Prefs.runInAll = on
                }
            }
        }
    }

    ConfirmSheet {
        id: remove
        property int index: -1
        body: qsTr("It goes from your snippets on this phone.")
        confirmText: qsTr("Delete snippet")
        onConfirmed: {
            app.removeSnippet(index)
            open = false
        }
    }
}
