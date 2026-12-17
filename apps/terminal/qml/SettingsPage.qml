import QtQuick
import Wild.Ui

// The Settings board: a preview of the terminal at the chosen size and
// colours, then Look, Keys, Sessions, Shell and SSH.
Page {
    id: page
    title: qsTr("Terminal settings")
    headerStyle: "title"

    readonly property var cursors: [
        ["block:1", qsTr("Block, blinking")], ["block:0", qsTr("Block, steady")],
        ["bar:1", qsTr("Bar, blinking")], ["bar:0", qsTr("Bar, steady")],
        ["underline:1", qsTr("Underline, blinking")], ["underline:0", qsTr("Underline, steady")]
    ]
    readonly property var extraKeyChoices: [["two", qsTr("Two rows above the keyboard")], ["off", qsTr("Off")]]
    readonly property string cursorValue: Prefs.cursorShape + ":" + (Prefs.cursorBlink ? 1 : 0)
    readonly property string shellPath: Prefs.shell.length > 0 ? Prefs.shell : app.defaultShell

    function choose(title, options, current, apply) {
        picker.title = title
        picker.options = options
        picker.current = current
        picker.apply = apply
        picker.open = true
    }
    function plural(n, one, many) {
        return n === 1 ? one : many.arg(n)
    }

    Component.onCompleted: {
        app.refreshKeys()
        app.refreshKnownHosts()
    }

    Gap { size: 8 }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        height: preview.implicitHeight + Theme.u(28)
        radius: Theme.u(16)
        color: TermColours.screenBg
        Accessible.ignored: true
        Column {
            id: preview
            x: Theme.u(16)
            y: Theme.u(14)
            width: parent.width - Theme.u(32)
            component Mono: Text {
                font.family: Prefs.mono
                font.pixelSize: Theme.fs(Prefs.fontSize)
                lineHeight: 1.5
                textFormat: Text.StyledText
                color: TermColours.screenInk
                width: parent.width
                elide: Text.ElideRight
            }
            readonly property color green: TermColours.screenGreen
            readonly property color dim: TermColours.screenDim
            readonly property color blue: TermColours.screenBlue
            Mono {
                text: "<font color='" + preview.green + "'>wild@phone</font><font color='" + preview.dim + "'>:</font>~<font color='"
                      + preview.dim + "'>$ </font>git status"
            }
            Mono { text: "On branch <font color='" + preview.blue + "'>main</font>" }
            Mono { text: "<font color='" + preview.green + "'>nothing to commit, working tree clean</font>" }
            Row {
                Mono {
                    width: implicitWidth
                    text: "<font color='" + preview.green + "'>wild@phone</font><font color='" + preview.dim + "'>:</font>~<font color='"
                          + preview.dim + "'>$ </font>"
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.fs(Prefs.fontSize) * 0.6
                    height: Prefs.cursorShape === "block" ? Theme.fs(Prefs.fontSize) * 1.1
                                                         : Prefs.cursorShape === "bar" ? Theme.fs(Prefs.fontSize) * 1.1 : 2
                    visible: blink.on
                    color: TermColours.screenInk
                    Timer {
                        id: blink
                        property bool on: true
                        interval: 525
                        running: Prefs.cursorBlink && page.visible
                        repeat: true
                        onTriggered: on = !on
                        onRunningChanged: on = true
                    }
                }
            }
        }
    }

    SectionHead { text: qsTr("Look") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "textsize"
            title: qsTr("Text size")
            subtitle: "JetBrains Mono"
            interactive: false
            Rectangle {
                width: Theme.u(36)
                height: Theme.u(36)
                radius: Theme.u(10)
                color: TermColours.fn
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Smaller text")
                Icon { anchors.centerIn: parent; path: "M6 12h12"; size: 18; strokeWidth: 1.8 }
                Pressable { anchors.fill: parent; radius: parent.radius; onClicked: Prefs.fontSize = Math.max(10, Prefs.fontSize - 1) }
            }
            Label {
                width: Theme.u(34)
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignHCenter
                text: String(Math.round(Prefs.fontSize))
                size: 15
                font.features: { "tnum": 1 }
            }
            Rectangle {
                width: Theme.u(36)
                height: Theme.u(36)
                radius: Theme.u(10)
                color: TermColours.fn
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Larger text")
                Icon { anchors.centerIn: parent; name: "plus"; size: 20; strokeWidth: 1.8 }
                Pressable { anchors.fill: parent; radius: parent.radius; onClicked: Prefs.fontSize = Math.min(18, Prefs.fontSize + 1) }
            }
        }
        BoardRow {
            icon: "palette"
            title: qsTr("Colours")
            subtitle: Prefs.label(Prefs.themes, Prefs.theme)
            onClicked: page.choose(qsTr("Colours"), Prefs.themes, Prefs.theme, (v) => Prefs.theme = v)
        }
        BoardRow {
            icon: "cursor"
            title: qsTr("Cursor")
            subtitle: Prefs.label(page.cursors, page.cursorValue)
            onClicked: page.choose(qsTr("Cursor"), page.cursors, page.cursorValue, (v) => {
                Prefs.cursorShape = v.split(":")[0]
                Prefs.cursorBlink = v.split(":")[1] === "1"
            })
        }
    }

    SectionHead { text: qsTr("Keys") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "keyboard"
            title: qsTr("Extra keys")
            subtitle: Prefs.label(page.extraKeyChoices, Prefs.extraKeys)
            onClicked: page.choose(qsTr("Extra keys"), page.extraKeyChoices, Prefs.extraKeys, (v) => Prefs.extraKeys = v)
        }
        BoardRow {
            icon: "volume"
            title: qsTr("Volume down as Ctrl")
            subtitle: qsTr("Hold it and tap a letter")
            onClicked: Prefs.volumeCtrl = !Prefs.volumeCtrl
            Switch { checked: Prefs.volumeCtrl; onToggled: (on) => Prefs.volumeCtrl = on }
        }
        BoardRow {
            icon: "vibrate"
            title: qsTr("Vibrate on key press")
            minHeight: 54
            onClicked: Prefs.vibrate = !Prefs.vibrate
            Switch { checked: Prefs.vibrate; onToggled: (on) => Prefs.vibrate = on }
        }
    }

    SectionHead { text: qsTr("Sessions") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "moon"
            title: qsTr("Run in the background")
            subtitle: qsTr("Sessions stay open when you leave")
            onClicked: Prefs.background = !Prefs.background
            Switch { checked: Prefs.background; onToggled: (on) => Prefs.background = on }
        }
        BoardRow {
            icon: "sun"
            title: qsTr("Keep screen on")
            subtitle: qsTr("While a session is open")
            onClicked: Prefs.keepScreenOn = !Prefs.keepScreenOn
            Switch { checked: Prefs.keepScreenOn; onToggled: (on) => Prefs.keepScreenOn = on }
        }
        BoardRow {
            icon: "bell"
            title: qsTr("Bell")
            subtitle: Prefs.label(Prefs.bells, Prefs.bell)
            onClicked: page.choose(qsTr("Bell"), Prefs.bells, Prefs.bell, (v) => Prefs.bell = v)
        }
    }

    SectionHead { text: qsTr("Shell") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "terminal"
            title: qsTr("Default shell")
            subtitle: page.shellPath
            mono: true
            onClicked: page.choose(qsTr("Default shell"), app.shells.map((s) => [s, s]), page.shellPath,
                                   (v) => Prefs.shell = v)
        }
        BoardRow {
            icon: "folder"
            title: qsTr("Start in")
            subtitle: Prefs.startIn
            mono: true
            onClicked: page.choose(qsTr("Start in"), app.folders.map((f) => [f, f]), Prefs.startIn, (v) => Prefs.startIn = v)
        }
        BoardRow {
            icon: "clock"
            title: qsTr("Command suggestions")
            subtitle: qsTr("From your history on this phone")
            onClicked: Prefs.suggestions = !Prefs.suggestions
            Switch { checked: Prefs.suggestions; onToggled: (on) => Prefs.suggestions = on }
        }
    }

    SectionHead { text: qsTr("SSH") }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        BoardRow {
            icon: "key"
            title: qsTr("Keys")
            subtitle: app.keys.length === 0 ? qsTr("No keys yet") : page.plural(app.keys.length, qsTr("1 key"), qsTr("%1 keys"))
            onClicked: page.pageStack.push(Qt.resolvedUrl("SessionsPage.qml"))
        }
        BoardRow {
            icon: "shield"
            title: qsTr("Known hosts")
            subtitle: app.knownHosts.length === 0 ? qsTr("None yet")
                                                  : page.plural(app.knownHosts.length, qsTr("1 host"), qsTr("%1 hosts"))
            onClicked: page.pageStack.push(Qt.resolvedUrl("KnownHostsPage.qml"))
        }
        BoardRow {
            icon: "arrow"
            title: qsTr("Agent forwarding")
            subtitle: Prefs.agentForwarding ? qsTr("On for every host you connect to") : qsTr("Off unless a host asks")
            onClicked: Prefs.agentForwarding = !Prefs.agentForwarding
            Switch { checked: Prefs.agentForwarding; onToggled: (on) => Prefs.agentForwarding = on }
        }
    }

    overlay: ChoiceSheet {
        id: picker
        property var apply: null
        onPicked: (v) => { if (apply) apply(v) }
    }
}
