// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtWebEngine
import Wild.Ui
import Wild.Platform
import WildBrowser

// A website asking for the camera, microphone or location. As on Android,
// two answers are needed: Browser asks whether this site may (each site is
// asked for itself), then the phone's own prompt asks whether Browser may,
// through the runtime's broker. That second prompt appears only until the
// person has answered it for Browser; the quick controls' switches still
// stop everything.
SheetFrame {
    id: flow
    property var queue: []
    property var current: null
    property var view: null
    property bool once: false
    property var resources: []
    readonly property string site: current ? Web.site(current.origin) : ""
    readonly property string what: {
        if (!current) return ""
        switch (current.permissionType) {
        case WebEnginePermission.PermissionType.Geolocation: return qsTr("know where you are")
        case WebEnginePermission.PermissionType.MediaAudioCapture: return qsTr("use your microphone")
        case WebEnginePermission.PermissionType.MediaVideoCapture: return qsTr("use your camera")
        default: return qsTr("use your camera and microphone")
        }
    }

    function ask(v, permission) {
        queue = [...queue, { view: v, permission: permission }]
        next()
    }
    function next() {
        if (current || queue.length === 0) {
            return
        }
        const [first, ...rest] = queue
        queue = rest
        current = first.permission
        view = first.view
        // Camera and microphone answers this site already has (QtWebEngine
        // keeps location answers itself, so it does not ask again).
        const kinds = mediaKinds(current.permissionType)
        if (kinds.length > 0 && !view.privateMode) {
            const answers = kinds.map(k => Settings.sitePermission(site, k))
            if (answers.indexOf("block") >= 0) {
                current.deny()
                finish()
                return
            }
            if (answers.every(a => a === "allow")) {
                once = false
                resources = resourcesFor(current.permissionType)
                askPhone()
                return
            }
        }
        open = true
    }
    function mediaKinds(type) {
        return type === WebEnginePermission.PermissionType.Geolocation ? [] : resourcesFor(type)
    }
    function remember(answer) {
        if (view && !view.privateMode) {
            for (const k of mediaKinds(current.permissionType)) {
                Settings.setSitePermission(site, k, answer)
            }
        }
    }
    function resourcesFor(type) {
        switch (type) {
        case WebEnginePermission.PermissionType.Geolocation: return ["location"]
        case WebEnginePermission.PermissionType.MediaAudioCapture: return ["microphone"]
        case WebEnginePermission.PermissionType.MediaVideoCapture: return ["camera"]
        default: return ["camera", "microphone"]
        }
    }
    function block() {
        remember("block")
        current.deny()
        finish()
    }
    function allow(thisTimeOnly) {
        once = thisTimeOnly
        if (!thisTimeOnly) {
            remember("allow")
        }
        open = false
        resources = resourcesFor(current.permissionType)
        askPhone()
    }
    // One resource at a time through the broker, which shows the shell's
    // prompt when Browser has no standing answer.
    function askPhone() {
        if (resources.length === 0) {
            if (once && view) {
                view.grantOnce(current)
            } else {
                current.grant()
            }
            finish()
            return
        }
        Platform.request(resources[0], qsTr("%1 asked to %2.").arg(site).arg(what))
    }
    Connections {
        target: Platform
        function onAnswered(resource, answer) {
            if (!flow.current || flow.resources.length === 0 || resource !== flow.resources[0]) {
                return
            }
            if (answer === "deny") {
                flow.current.deny()
                flow.finish()
                return
            }
            flow.resources = flow.resources.slice(1)
            flow.askPhone()
        }
    }
    function finish() {
        open = false
        current = null
        view = null
        resources = []
        Qt.callLater(next)
    }

    dismissable: false

    Label {
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("%1 wants to %2").arg(flow.site).arg(flow.what)
        size: 22
        weight: 600
    }
    Label {
        width: parent.width
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 15
        text: qsTr("You can change this later from the site's shield.")
    }
    Button {
        width: parent.width
        text: qsTr("Allow on this site")
        style: "primary"
        onClicked: flow.allow(false)
    }
    Button {
        width: parent.width
        text: qsTr("Allow this time")
        style: "secondary"
        onClicked: flow.allow(true)
    }
    Button {
        width: parent.width
        text: qsTr("Block")
        style: "secondary"
        onClicked: flow.block()
    }
}
