import QtQuick
import Wild.Ui
import Zignal

// The conversation list, on the Messages list's layout: title with the
// gradient New chat button, search, one row per conversation.
Item {
    id: page
    property var app
    property Item pageStack
    property bool picking: false

    readonly property var shown: {
        const q = query.text.trim().toLowerCase()
        const all = page.picking ? page.contacts : page.app.threads
        if (q.length === 0) return all
        return all.filter(t => (page.app.title(t.id) || t.title || "").toLowerCase().indexOf(q) >= 0
            || (t.last && t.last.body && t.last.body.toLowerCase().indexOf(q) >= 0))
    }
    property var contacts: []

    // Back leaves the contact picker before it leaves the app.
    onPickingChanged: picking ? BackHandlers.add(page, function () { page.picking = false; return true })
                              : BackHandlers.remove(page)

    function when(ms) {
        const d = new Date(ms)
        const now = new Date()
        if (d.toDateString() === now.toDateString()) return Qt.formatTime(d, "HH:mm")
        const y = new Date(now.getTime() - 86400000)
        if (d.toDateString() === y.toDateString()) return qsTr("Yesterday")
        if (now.getTime() - ms < 6 * 86400000) return Qt.locale().dayName(d.getDay(), Locale.ShortFormat)
        return Qt.formatDate(d, "d MMM")
    }

    function preview(t) {
        const m = t.last
        if (!m) return t.group ? qsTr("%n members", "", t.members) : ""
        if (m.deleted) return qsTr("This message was deleted")
        const who = m.outgoing ? qsTr("You: ") : ""
        if (m.body) return who + m.body
        if (m.attachments && m.attachments.length > 0) {
            const ct = m.attachments[0].contentType || ""
            return who + (ct.indexOf("image/") === 0 ? qsTr("Photo") : ct.indexOf("video/") === 0 ? qsTr("Video")
                : ct.indexOf("audio/") === 0 ? qsTr("Voice note") : qsTr("Attachment"))
        }
        if (m.kind === "call") return qsTr("Call")
        return ""
    }

    function startPicking() {
        Signal.command({ op: "contacts" }, function (r) {
            page.contacts = (r.contacts || []).map(c => ({ id: c.id, title: c.title || c.phone || "", group: false, contact: true }))
                .sort((a, b) => a.title.localeCompare(b.title))
            page.picking = true
        })
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
    }

    Item {
        id: header
        width: parent.width
        y: Theme.topInset + Theme.u(56 - 34 + 8)
        height: Theme.u(44)

        RoundButton {
            id: back
            visible: page.picking
            x: Theme.u(16)
            icon: "back"
            onClicked: page.picking = false
        }
        Label {
            x: page.picking ? back.x + back.width + Theme.u(12) : Theme.u(22)
            anchors.verticalCenter: parent.verticalCenter
            text: page.picking ? qsTr("New chat") : Branding.appName
            size: page.picking ? 24 : 32
            weight: 600
            tracking: -0.015
            Accessible.role: Accessible.Heading
        }
        RoundButton {
            visible: !page.picking
            anchors.right: newChat.left
            anchors.rightMargin: Theme.u(10)
            icon: "none"
            iconSize: 0
            Accessible.name: qsTr("Settings")
            Icon { anchors.centerIn: parent; name: "person"; size: 20 }
            onClicked: page.pageStack.push(page.app.settingsPage, {})
        }
        Item {
            id: newChat
            visible: !page.picking
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(20)
            width: Theme.u(44)
            height: width
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("New chat")
            AccentFill { anchors.fill: parent }
            Icon {
                anchors.centerIn: parent
                name: "plus"
                size: 22
                color: Theme.accentInk
            }
            Pressable {
                anchors.fill: parent
                radius: width / 2
                onClicked: page.startPicking()
            }
        }
    }

    Rectangle {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(14)
        height: Theme.u(50)
        radius: Theme.u(14)
        color: Theme.surface1
        border.color: Theme.border
        border.width: 1
        Icon {
            id: glass
            x: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: Theme.textSecondary
        }
        TextInput {
            id: query
            anchors.left: glass.right
            anchors.leftMargin: Theme.u(10)
            anchors.right: parent.right
            anchors.rightMargin: Theme.u(18)
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.fs(16)
            selectionColor: Theme.selection
            Label {
                visible: query.text.length === 0
                anchors.verticalCenter: parent.verticalCenter
                text: page.picking ? qsTr("Search contacts") : qsTr("Search")
                size: 16
                color: Theme.textSecondary
            }
        }
    }

    Banner {
        id: offline
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        anchors.top: search.bottom
        anchors.topMargin: visible ? Theme.u(10) : 0
        height: visible ? implicitHeight : 0
        readonly property bool sharing: Shell.shared.length > 0 || Shell.sharedText.length > 0
        visible: sharing || Signal.lastError.kind === "no-internet" || Signal.lastError.action === "relink"
        tone: sharing ? "info" : "attention"
        title: sharing ? qsTr("Choose who to send it to")
             : Signal.lastError.action === "relink" ? qsTr("This phone is no longer linked") : qsTr("Waiting for a connection")
        body: sharing ? qsTr("%n item(s) shared to %1.", "", Shell.shared.length + (Shell.sharedText.length > 0 ? 1 : 0)).arg(Branding.appName)
            : Signal.lastError.action === "relink" ? qsTr("Link it again from Settings.") : qsTr("Messages will arrive when the phone is back online.")
    }

    ScrollList {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: offline.bottom
        anchors.topMargin: Theme.u(6)
        anchors.bottom: parent.bottom
        clip: true
        model: page.shown
        refreshable: !page.picking
        refreshing: false
        onRefresh: { Signal.command({ op: "reconnect" }); page.app.reloadThreads() }
        delegate: Item {
            id: row
            required property var modelData
            readonly property string name: page.app.title(modelData.id) || modelData.title || ""
            readonly property int unread: page.app.unread[modelData.id] || 0
            width: list.width
            height: Math.max(Theme.u(76), texts.height + Theme.u(28))
            Accessible.role: Accessible.Button
            Accessible.name: name + ", " + page.preview(modelData)

            Avatar {
                id: avatar
                x: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                name: row.name
                size: 52
            }
            Column {
                id: texts
                anchors.left: avatar.right
                anchors.leftMargin: Theme.u(14)
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(20)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.u(3)
                Item {
                    width: parent.width
                    height: nameLabel.height
                    Label {
                        id: nameLabel
                        width: parent.width - timeLabel.width - Theme.u(8)
                        text: row.name
                        size: 17
                        weight: 600
                        elide: Text.ElideRight
                    }
                    Label {
                        id: timeLabel
                        anchors.right: parent.right
                        anchors.baseline: nameLabel.baseline
                        text: row.modelData.last ? page.when(row.modelData.last.time) : ""
                        size: 13
                        color: row.unread > 0 ? Theme.accent : Theme.textSecondary
                    }
                }
                Label {
                    width: parent.width
                    visible: text.length > 0
                    text: page.preview(row.modelData)
                    size: 15
                    color: row.unread > 0 ? Theme.textPrimary : Theme.textSecondary
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
            Rectangle {
                anchors.left: texts.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.surface2
            }
            Pressable {
                anchors.fill: parent
                onClicked: {
                    page.picking = false
                    page.app.openThread(row.modelData.id)
                }
            }
        }
    }

    Column {
        visible: list.count === 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: search.bottom
        anchors.topMargin: Theme.u(120)
        width: parent.width - Theme.u(80)
        spacing: Theme.u(8)
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: query.text.length > 0 ? qsTr("Nothing matches")
                : !Signal.synced ? qsTr("Fetching your messages")
                : page.picking ? qsTr("No contacts yet") : qsTr("No conversations yet")
            size: 20
            weight: 600
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: query.text.length === 0 && Signal.synced
            text: page.picking ? qsTr("People appear here once you have chatted, or when your main phone shares its contacts.")
                : qsTr("Messages you send and receive are kept on this phone, encrypted.")
            size: 15
            color: Theme.textSecondary
        }
    }
}
