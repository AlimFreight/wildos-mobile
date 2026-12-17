import QtQuick
import Wild.Ui
import "format.js" as Format

// The Session board: the open sessions along the top with New session and
// the menu, the terminal, a status line (what it is, where, how big), the
// suggestions and Snippets row, the extra keys and Terminal's keyboard.
Item {
    id: page
    property Item pageStack
    readonly property var session: app.session
    property bool keyboardShown: true
    readonly property bool onTop: !pageStack || pageStack.currentItem === page
    onOnTopChanged: if (onTop) focusTerminal()

    readonly property var matches: {
        const s = page.session
        if (!Prefs.suggestions || !s || s.altScreen || !s.running) return []
        return app.historyRevision >= 0 ? app.suggestions(s.target, s.lineKnown ? s.line : "", 2) : []
    }
    readonly property string ghost: {
        const s = page.session
        if (!s || !s.lineKnown || s.line.length === 0 || page.matches.length === 0) return ""
        const c = page.matches[0].command
        return c.indexOf(s.line) === 0 ? c.slice(s.line.length) : ""
    }

    function markOf(s) {
        if (!s || s.ended) return TermColours.ended
        return s.kind === "ssh" ? TermColours.ssh : Theme.accent
    }
    function ensureSession() {
        if (app.sessions.length === 0) app.newLocal(Prefs.shell, Prefs.startIn)
    }
    function buzz() {
        if (Prefs.vibrate) app.buzz("button-pressed")
    }
    function type(t) {
        buzz()
        view.typeText(t)
    }
    function press(k) {
        buzz()
        view.pressKey(k)
    }
    function focusTerminal() {
        view.forceActiveFocus()
    }

    Component.onCompleted: {
        ensureSession()
        focusTerminal()
    }
    Connections {
        target: app
        function onSessionsChanged() {
            if (app.sessions.length === 0) Qt.callLater(page.ensureSession)
        }
        function onCurrentChanged() {
            selectionBar.visible = false
        }
    }
    Connections {
        target: page.session
        ignoreUnknownSignals: true
        function onBell() {
            if (Prefs.bell === "vibrate") app.buzz("bell")
            else if (Prefs.bell === "flash") flash.restart()
        }
    }
    readonly property bool keepAwake: Prefs.keepScreenOn && app.sessions.length > 0
    onKeepAwakeChanged: app.setKeepScreenOn(keepAwake)

    // Back puts the keyboard away first, as with the phone's own.
    readonly property bool takesBack: keyboardShown && onTop
    onTakesBackChanged: takesBack ? BackHandlers.add(page, () => { page.keyboardShown = false }) : BackHandlers.remove(page)
    Component.onDestruction: BackHandlers.remove(page)

    Rectangle {
        anchors.fill: parent
        color: view.background
    }

    Item {
        id: bar
        y: Theme.topInset
        width: parent.width
        height: Theme.u(4 + 40 + 8)

        Flickable {
            id: tabs
            x: Theme.u(8)
            y: Theme.u(4)
            width: newButton.x - x - Theme.u(4)
            height: Theme.u(40)
            contentWidth: tabRow.width
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Row {
                id: tabRow
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(4)
                Repeater {
                    model: app.sessions
                    SessionTab {
                        required property var modelData
                        required property int index
                        name: modelData.name
                        mark: page.markOf(modelData)
                        current: index === app.current
                        onClicked: {
                            app.current = index
                            page.focusTerminal()
                        }
                    }
                }
            }
        }
        IconButton {
            id: newButton
            x: menuButton.x - width - Theme.u(4)
            y: Theme.u(4)
            icon: "plus"
            Accessible.name: qsTr("New session")
            onClicked: page.pageStack.push(Qt.resolvedUrl("SessionsPage.qml"))
        }
        IconButton {
            id: menuButton
            x: parent.width - width - Theme.u(8)
            y: Theme.u(4)
            filled: false
            iconSize: 22
            path: "M12 4.3a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4zM12 10.8a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4zM12 17.3a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4z"
            Accessible.name: qsTr("Terminal menu")
            onClicked: page.pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
        }
    }

    Item {
        id: screen
        anchors.top: bar.bottom
        anchors.bottom: status.top
        width: parent.width
        clip: true

        TerminalView {
            id: view
            anchors.fill: parent
            anchors.leftMargin: Theme.u(12)
            anchors.rightMargin: Theme.u(12)
            anchors.topMargin: Theme.u(10)
            anchors.bottomMargin: Theme.u(8)
            session: page.session
            // Only while this page is on top: a page over it gets Esc and its fields.
            focus: page.onTop
            pixelSize: Theme.fs(Prefs.fontSize)
            families: [Prefs.mono, "DejaVu Sans Mono", "monospace"]
            theme: TermColours.scheme
            cursorShape: Prefs.cursorShape
            cursorBlink: Prefs.cursorBlink
            volumeCtrl: Prefs.volumeCtrl
            selectionColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.35)
            ghost: page.ghost

            property real pinchBase: Prefs.fontSize
            onPinchStarted: pinchBase = Prefs.fontSize
            onPinchUpdated: (scale) => Prefs.fontSize = Math.max(10, Math.min(18, Math.round(pinchBase * scale)))
            onTapped: {
                selectionBar.visible = false
                page.keyboardShown = true
            }
            onSelectionFinished: {
                if (!hasSelection) return
                selectionBar.canCopy = true
                selectionBar.place(selectionRect.x + selectionRect.width / 2, selectionRect.y, selectionRect.y + selectionRect.height)
            }
            onHeldEmpty: (x, y) => {
                selectionBar.canCopy = false
                selectionBar.place(x, y, y)
            }
            onSelectionChanged: if (!hasSelection && selectionBar.canCopy) selectionBar.visible = false
        }

        Rectangle {
            id: flashCover
            anchors.fill: parent
            color: TermColours.flash
            opacity: 0
            SequentialAnimation on opacity {
                id: flash
                running: false
                NumberAnimation { to: 0.18; duration: Theme.ms(60) }
                NumberAnimation { to: 0; duration: Theme.ms(220) }
            }
        }

        // Back at the newest line after reading back through the scrollback.
        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(12)
            width: Theme.u(40)
            height: Theme.u(40)
            radius: Theme.u(10)
            color: TermColours.barRaised
            visible: view.scrolledBack
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Back to the newest line")
            Icon {
                anchors.centerIn: parent
                name: "chevronDown"
                size: 20
            }
            Pressable {
                anchors.fill: parent
                radius: parent.radius
                onClicked: view.scrollToBottom()
            }
        }

        Rectangle {
            id: ended
            visible: page.session !== null && page.session !== undefined && page.session.ended
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.u(12)
            height: endedColumn.implicitHeight + Theme.u(32)
            radius: Theme.u(16)
            color: TermColours.barTile
            MouseArea { anchors.fill: parent }
            Column {
                id: endedColumn
                x: Theme.u(18)
                y: Theme.u(16)
                width: parent.width - Theme.u(36)
                spacing: Theme.u(12)
                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    size: 16
                    weight: 600
                    text: {
                        const s = page.session
                        if (!s) return ""
                        if (s.kind === "ssh")
                            return s.exitStatus === 255 ? qsTr("Could not connect to %1").arg(s.target)
                                                        : qsTr("Connection to %1 closed").arg(s.target)
                        return s.exitStatus === 0 ? qsTr("The shell has ended")
                                                  : qsTr("The shell ended with status %1").arg(s.exitStatus)
                    }
                }
                Row {
                    spacing: Theme.u(10)
                    Button {
                        size: "small"
                        text: page.session && page.session.kind === "ssh" ? qsTr("Reconnect") : qsTr("Start again")
                        onClicked: {
                            page.session.restart()
                            page.focusTerminal()
                        }
                    }
                    Button {
                        size: "small"
                        style: "secondary"
                        text: qsTr("Close session")
                        onClicked: app.closeSession(app.current)
                    }
                }
            }
        }
    }

    Rectangle {
        id: status
        anchors.bottom: suggestionBar.top
        width: parent.width
        height: Theme.u(24)
        color: view.background
        Rectangle {
            width: parent.width
            height: 1
            color: TermColours.barHairline
        }
        Label {
            anchors.left: parent.left
            anchors.leftMargin: Theme.u(12)
            anchors.right: sizeLabel.left
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: parent.verticalCenter
            size: 11
            color: TermColours.barSoft(0.5)
            elide: Text.ElideMiddle
            text: {
                const s = page.session
                if (!s) return ""
                if (s.kind === "ssh") return "SSH · " + s.target + (s.ended ? " · " + qsTr("closed") : "")
                const where = s.cwd.length > 0 ? " · " + Format.folder(s.cwd, app.home) : ""
                return qsTr("Local") + " · " + s.shellName + where
            }
        }
        Label {
            id: sizeLabel
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(12)
            anchors.verticalCenter: parent.verticalCenter
            size: 11
            font.features: { "tnum": 1 }
            color: TermColours.barSoft(0.5)
            text: view.cols + " × " + view.rows
        }
    }

    SuggestionBar {
        id: suggestionBar
        anchors.bottom: extraKeys.visible ? extraKeys.top : keyboard.top
        width: parent.width
        items: page.matches
        onPicked: (command) => {
            page.buzz()
            page.session.complete(command)
            page.focusTerminal()
        }
        onSnippets: snippets.show()
    }

    ExtraKeys {
        id: extraKeys
        anchors.bottom: keyboard.visible ? keyboard.top : parent.bottom
        width: parent.width
        visible: Prefs.extraKeys !== "off"
        ctrl: view.ctrl
        alt: view.alt
        onTyped: (t) => page.type(t)
        onPressed: (k) => page.press(k)
        onToggled: (m) => {
            page.buzz()
            if (m === "ctrl") view.ctrl = !view.ctrl
            else view.alt = !view.alt
        }
    }

    TermKeyboard {
        id: keyboard
        z: 2
        anchors.bottom: parent.bottom
        width: parent.width
        height: implicitHeight
        visible: page.keyboardShown
        onTyped: (t) => page.type(t)
        onPressed: (k) => page.press(k)
    }

    SelectionBar {
        id: selectionBar
        visible: false
        z: 5
        function place(cx, top, bottom) {
            const base = screen.y + view.y
            x = Math.max(Theme.u(8), Math.min(page.width - width - Theme.u(8), view.x + cx - width / 2))
            const above = base + top - height - Theme.u(10)
            y = above > bar.y + bar.height ? above : base + bottom + Theme.u(10)
            visible = true
        }
        onCopy: {
            app.copy(view.selectedText())
            view.clearSelection()
            visible = false
            app.say(qsTr("Copied"))
            page.focusTerminal()
        }
        onPaste: {
            if (page.session) page.session.paste(app.clipboard())
            view.clearSelection()
            visible = false
            page.focusTerminal()
        }
    }

    SnippetsSheet {
        id: snippets
        onRun: (command) => {
            if (Prefs.runInAll) {
                let n = 0
                let last = ""
                for (const s of app.sessions) {
                    if (s.running) {
                        s.run(command)
                        last = s.name
                        ++n
                    }
                }
                if (n > 0) sentTo(n === 1 ? last : qsTr("%1 sessions").arg(n))
            } else if (page.session && page.session.running) {
                page.session.run(command)
                sentTo(page.session.name)
            }
        }
        onAdd: {
            newSnippet.show()
            if (page.session && page.session.lineKnown) newSnippet.second = page.session.line
        }
        onOpenChanged: if (!open) page.focusTerminal()
    }

    FormSheet {
        id: newSnippet
        title: qsTr("New snippet")
        firstLabel: qsTr("Name, such as Restart the web server")
        secondLabel: qsTr("Command")
        secondMono: true
        actionText: qsTr("Save snippet")
        onDone: {
            if (second.trim().length === 0) return
            app.addSnippet(first, second)
            open = false
        }
    }
}
