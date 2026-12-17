// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtWebEngine
import Wild.Ui
import WildBrowser

// Site information (Browser board, Site info): the site's letter, host and
// page title with a close button; whether the connection is secure; what
// the site may use (Permissions); and the shield for it (Privacy), which
// blocks ads, trackers, third-party cookies and fingerprinting together.
SheetFrame {
    id: sheet
    property var view: null
    readonly property string host: view ? Web.host(view.url) : ""
    readonly property string site: view ? Web.site(view.url) : ""
    readonly property bool web: host.length > 0
    readonly property bool secure: !!view && view.url.toString().startsWith("https:")
    readonly property bool up: Shield.revision < 0 ? true : Shield.isUp(host)
    readonly property int blocked: Shield.revision < 0 ? 0 : Shield.blocked(host)
    readonly property var profile: view ? view.profile : null

    function notificationsAllowed() {
        const p = permission(WebEnginePermission.PermissionType.Notifications)
        return !!p && p.state === WebEnginePermission.State.Granted
    }
    function permission(type) {
        return profile && web ? profile.queryPermission(view.url, type) : null
    }
    // Revisited each time the sheet opens, since sites change them.
    property int permissionRevision: 0
    onOpenChanged: if (open) permissionRevision++

    readonly property color secondary: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.62)

    Item {
        width: parent.width
        height: Theme.u(44)
        LetterTile {
            x: Theme.u(4)
            anchors.verticalCenter: parent.verticalCenter
            visible: sheet.web
            host: Web.displayHost(sheet.view ? sheet.view.url : "")
            size: 36
            letterSize: 17
        }
        Column {
            x: Theme.u(sheet.web ? 52 : 4)
            width: parent.width - x - Theme.u(52)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(2)
            Label {
                width: parent.width
                text: sheet.web ? Web.displayHost(sheet.view.url) : qsTr("No site open")
                size: 18
                weight: 600
                elide: Text.ElideRight
            }
            Label {
                width: parent.width
                visible: sheet.web && text.length > 0
                text: sheet.view ? sheet.view.title : ""
                size: 14
                color: sheet.secondary
                elide: Text.ElideRight
            }
        }
        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(40)
            height: width
            radius: Theme.u(12)
            color: "#1a1d23"
            Icon { anchors.centerIn: parent; path: "M6 6l12 12M18 6L6 18"; size: 20; color: "#ffffff" }
            Pressable {
                anchors.fill: parent
                radius: parent.radius
                onClicked: sheet.open = false
                Accessible.name: qsTr("Close")
            }
        }
    }

    ListGroup {
        width: parent.width
        visible: sheet.web
        ListRow {
            icon: sheet.secure ? "lock" : "warning"
            iconColor: sheet.secure ? Theme.textPrimary : Theme.textDestructive
            title: sheet.secure ? qsTr("Connection is secure") : qsTr("Connection is not secure")
            subtitle: sheet.secure ? qsTr("Certificate is valid") : qsTr("What you send here can be read on the way")
            chevron: false
            interactive: false
        }
    }

    Label {
        visible: sheet.web
        x: Theme.u(6)
        text: qsTr("Permissions")
        size: 14
        weight: 600
        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
    }
    ListGroup {
        width: parent.width
        visible: sheet.web
        ListRow {
            readonly property var perm: sheet.permissionRevision < 0 ? null : sheet.permission(WebEnginePermission.PermissionType.Geolocation)
            icon: "location"
            title: qsTr("Location")
            subtitle: !perm || perm.state === WebEnginePermission.State.Ask ? qsTr("Ask every time")
                      : perm.state === WebEnginePermission.State.Granted ? qsTr("Allowed") : qsTr("Blocked")
            chevron: false
            interactive: !!perm && perm.state !== WebEnginePermission.State.Ask
            onClicked: { perm.reset(); sheet.permissionRevision++ }
        }
        Repeater {
            model: [
                { kind: "camera", name: qsTr("Camera"), icon: "camera" },
                { kind: "microphone", name: qsTr("Microphone"), icon: "microphone" }
            ]
            delegate: ListRow {
                required property var modelData
                readonly property string answer: sheet.permissionRevision < 0 ? "" : sheet.web ? Settings.sitePermission(sheet.site, modelData.kind) : ""
                icon: modelData.icon
                title: modelData.name
                subtitle: answer === "allow" ? qsTr("Allowed") : answer === "" ? qsTr("Ask every time") : qsTr("Blocked")
                chevron: false
                interactive: answer.length > 0
                onClicked: { Settings.setSitePermission(sheet.site, modelData.kind, ""); sheet.permissionRevision++ }
            }
        }
        ListRow {
            visible: !!sheet.view && !sheet.view.privateMode
            icon: "bell"
            title: qsTr("Notifications")
            subtitle: sheet.permissionRevision >= 0 && sheet.notificationsAllowed() ? qsTr("Allowed") : qsTr("Blocked")
            chevron: false
            interactive: false
            Switch {
                anchors.verticalCenter: parent.verticalCenter
                checked: sheet.permissionRevision >= 0 && sheet.notificationsAllowed()
                onToggled: (on) => {
                    const p = sheet.permission(WebEnginePermission.PermissionType.Notifications)
                    if (p) { on ? p.grant() : p.deny() }
                    sheet.permissionRevision++
                }
            }
        }
    }

    Label {
        visible: sheet.web
        x: Theme.u(6)
        text: qsTr("Privacy")
        size: 14
        weight: 600
        color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.6)
    }
    ListGroup {
        width: parent.width
        visible: sheet.web
        ListRow {
            icon: "shield"
            title: qsTr("Block ads and trackers")
            subtitle: !sheet.up ? qsTr("Off for %1").arg(sheet.site)
                      : sheet.blocked === 0 ? qsTr("Nothing to block on this page")
                      : qsTr("%n blocked on this page", "", sheet.blocked)
            chevron: false
            interactive: false
            Switch {
                anchors.verticalCenter: parent.verticalCenter
                checked: sheet.up
                onToggled: (on) => {
                    Shield.setUp(sheet.host, on)
                    if (sheet.view) sheet.view.reload()
                }
            }
        }
    }

    Label {
        width: parent.width
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 13
        text: FilterLists.published.getTime ? qsTr("%1 blocked on this phone so far. %2, published %3, updated by Wild OS.")
                                                  .arg(Shield.totalBlocked.toLocaleString(Qt.locale(), "f", 0))
                                                  .arg(FilterLists.names.join(" and "))
                                                  .arg(FilterLists.published.toLocaleDateString(Qt.locale(), Locale.ShortFormat))
                                            : ""
    }
}
