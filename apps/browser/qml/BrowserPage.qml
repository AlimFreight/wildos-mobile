// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Window
import QtWebEngine
import Wild.Ui
import Wild.Platform
import WildBrowser

// The browsing screen (Browser board, Page): the address bar under the
// status bar, the page, the toolbar along the bottom, and the sheets the
// page can raise. A blank tab shows the new tab page. Every open tab keeps
// its own WebView; only the current one is shown.
Item {
    id: page
    property Item pageStack

    property bool privateMode: false
    readonly property var tabs: privateMode ? privateTabs : normalTabs
    property WebView view: null
    property bool barHidden: false
    property bool finding: false
    property bool fullScreen: false
    // A page going full screen (a video) takes the whole window, and the
    // window takes the whole screen: the shell keeps its status bar and home
    // bar off a full screen window, where they would otherwise lie over the
    // page.
    property int visibilityBeforeFullScreen: Window.AutomaticVisibility
    onFullScreenChanged: {
        const w = page.Window.window
        if (!w) {
            return
        }
        if (fullScreen) {
            visibilityBeforeFullScreen = w.visibility
            w.visibility = Window.FullScreen
        } else {
            w.visibility = visibilityBeforeFullScreen
        }
    }
    readonly property alias normalTabsModel: normalTabs
    readonly property alias privateTabsModel: privateTabs

    TabsModel {
        id: normalTabs
        privateMode: false
        Component.onCompleted: loadInitialTabs(Web.initialUrl)
    }
    TabsModel {
        id: privateTabs
        privateMode: true
        Component.onCompleted: loadInitialTabs("")
    }

    function currentView() {
        const rep = privateMode ? privateViews : normalViews
        return tabs.count > 0 ? rep.itemAt(tabs.currentTab) : null
    }
    function refreshView() {
        view = currentView()
        barHidden = false
    }
    Connections { target: normalTabs; function onCurrentTabChanged() { page.refreshView() } function onCountChanged() { page.refreshView() } }
    Connections { target: privateTabs; function onCurrentTabChanged() { page.refreshView() } function onCountChanged() { page.refreshView() } }
    onPrivateModeChanged: refreshView()

    function open(text) {
        const target = Web.fromInput(text)
        if (target.length === 0) {
            return
        }
        if (view) {
            view.url = target
        } else {
            tabs.newTab(target)
        }
    }
    function newTab(isPrivate) {
        privateMode = isPrivate
        // The new tab page (NewTabPage.qml) until something is opened.
        tabs.newTab("about:blank")
    }
    // Back from the edges, on this screen: out of a full screen video first,
    // then the page's own history.
    function goBack() {
        if (fullScreen && view) {
            view.triggerWebAction(WebEngineView.ExitFullScreen)
            return true
        }
        if (view && view.canGoBack) {
            view.goBack()
            return true
        }
        return false
    }
    function openMenu() { menuSheet.open = true }
    function showTabs() {
        grabThumbnail(() => pageStack.push(Qt.resolvedUrl("TabsPage.qml"), { browser: page }))
    }
    // A picture of the page for its tab card, saved beside the tab (in
    // memory for private tabs).
    function grabThumbnail(done) {
        const v = view
        if (!v || v.width <= 0) {
            done()
            return
        }
        const t = tabs
        const i = tabs.currentTab
        const ok = v.grabToImage((result) => {
            const path = t.thumbnailPath(i)
            if (path.length > 0 && result.saveToFile(path)) {
                t.setThumbnail(i, "file://" + path)
            } else {
                t.setThumbnail(i, result.url)
            }
            done()
        }, Qt.size(v.width / 2, v.height / 2))
        if (!ok) {
            done()
        }
    }
    // Measuring mode (Web.measureUrls): load each address in turn in the
    // current tab and print how long each took.
    property int measureIndex: -1
    function measureNext() {
        measureIndex++
        if (measureIndex < Web.measureUrls.length) {
            Web.measure("start " + Web.host(Web.measureUrls[measureIndex]))
            if (Web.measureTabs && measureIndex > 0) {
                tabs.newTab(Web.measureUrls[measureIndex])
            } else {
                view.url = Web.measureUrls[measureIndex]
            }
        } else {
            Web.measure("done")
        }
    }
    Timer { id: measureGap; interval: 3000; onTriggered: page.measureNext() }
    Connections {
        target: page.view
        enabled: page.measureIndex >= 0
        function onMeasured() { measureGap.restart() }
    }
    Component.onCompleted: if (Web.measureUrls.length > 0) Qt.callLater(() => { page.refreshView(); page.measureNext() })

    function toast(text) {
        toastLabel.text = text
        toastBox.shown = true
        toastTimer.restart()
    }

    Rectangle { anchors.fill: parent; color: Theme.bgApp }

    // The pages, between the address bar and the toolbar.
    Item {
        id: viewport
        anchors.fill: parent
        anchors.topMargin: page.fullScreen ? 0 : Theme.topInset + bar.height - bar.offset
        anchors.bottomMargin: page.fullScreen ? 0 : toolbar.height - toolbar.offset

        Repeater {
            id: normalViews
            model: normalTabs
            delegate: WebView {
                tabs: normalTabs
                anchors.fill: parent
                current: !page.privateMode && index === normalTabs.currentTab
                visible: current
                onContextMenu: (r) => contextSheet.show(this, r)
                onJsDialog: (r) => dialogSheet.show(r)
                onAuthDialog: (r) => authSheet.show(r)
                onFileDialog: (r) => filePicker.show(r)
                onPermissionAsked: (p) => permissions.ask(this, p)
                onSelectionMenu: (r) => selectionBar.show(this, r)
                onFullScreen: (on) => page.fullScreen = on
            }
            onItemAdded: page.refreshView()
        }
        Repeater {
            id: privateViews
            model: privateTabs
            delegate: WebView {
                tabs: privateTabs
                anchors.fill: parent
                current: page.privateMode && index === privateTabs.currentTab
                visible: current
                onContextMenu: (r) => contextSheet.show(this, r)
                onJsDialog: (r) => dialogSheet.show(r)
                onAuthDialog: (r) => authSheet.show(r)
                onFileDialog: (r) => filePicker.show(r)
                onPermissionAsked: (p) => permissions.ask(this, p)
                onSelectionMenu: (r) => selectionBar.show(this, r)
                onFullScreen: (on) => page.fullScreen = on
            }
            onItemAdded: page.refreshView()
        }

        // No tab at all, or a blank private tab, which says what private
        // means; a blank normal tab shows the new tab page instead.
        Rectangle {
            anchors.fill: parent
            visible: !page.view || (page.privateMode && page.view.url.toString() === "about:blank")
            color: Theme.bgPage
            Column {
                anchors.centerIn: parent
                width: parent.width - Theme.u(64)
                spacing: Theme.u(12)
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: page.privateMode ? "eyeOff" : "globe"
                    size: 40
                    color: page.privateMode ? Theme.privacyOn : Theme.textSecondary
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: page.privateMode ? qsTr("Private tab") : qsTr("No tabs open")
                    size: 22
                    weight: 600
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: Theme.textSecondary
                    size: 15
                    text: page.privateMode
                          ? qsTr("Private tabs leave no history on this phone. Their cookies and site data are kept in memory only and are gone when Browser closes. Sites and your network can still see what you do.")
                          : qsTr("Type an address or a search above.")
                }
            }
        }

        // HTTPS-only: the site would not load securely.
        Rectangle {
            anchors.fill: parent
            visible: !!page.view && page.view.httpsFailedHost.length > 0
            color: Theme.bgPage
            Column {
                anchors.centerIn: parent
                width: parent.width - Theme.u(48)
                spacing: Theme.u(16)
                Icon { name: "warning"; size: 36; color: Theme.textDestructive; anchors.horizontalCenter: parent.horizontalCenter }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("%1 does not offer a secure connection").arg(page.view ? page.view.httpsFailedHost : "")
                    size: 22
                    weight: 600
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: Theme.textSecondary
                    size: 15
                    text: qsTr("Browser only opens sites over HTTPS. Over the connection this site offers, your network and anyone on it could see and change what you send and receive.")
                }
                Button {
                    width: parent.width
                    text: qsTr("Go back")
                    style: "primary"
                    onClicked: page.view.canGoBack ? page.view.goBack() : page.view.stop()
                }
                Button {
                    width: parent.width
                    text: qsTr("Continue to the site, not secure")
                    style: "secondary"
                    onClicked: {
                        const host = page.view.httpsFailedHost
                        Shield.allowHttp(host)
                        page.view.httpsFailedHost = ""
                        page.view.url = "http://" + host + "/"
                    }
                }
            }
        }

        // A certificate the page's own security could not check.
        Rectangle {
            anchors.fill: parent
            visible: !!page.view && page.view.certErrors.length > 0
            color: Theme.bgPage
            Column {
                anchors.centerIn: parent
                width: parent.width - Theme.u(48)
                spacing: Theme.u(16)
                Icon { name: "warning"; size: 36; color: Theme.textDestructive; anchors.horizontalCenter: parent.horizontalCenter }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("This connection is not private")
                    size: 22
                    weight: 600
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: Theme.textSecondary
                    size: 15
                    text: page.view && page.view.certErrors.length > 0
                          ? qsTr("%1 sent a certificate that cannot be trusted: %2").arg(Web.host(page.view.certErrors[0].url)).arg(page.view.certErrors[0].description)
                          : ""
                }
                Button {
                    width: parent.width
                    text: qsTr("Go back")
                    style: "primary"
                    onClicked: page.view.resolveCertificateError(false)
                }
                Button {
                    visible: page.view && page.view.certErrors.length > 0 && page.view.certErrors[0].overridable
                    width: parent.width
                    text: qsTr("Open anyway")
                    style: "destructive"
                    onClicked: page.view.resolveCertificateError(true)
                }
            }
        }

        // Pull down at the top of a page to load it again. The page keeps
        // its own scrolling; this only watches the finger.
        PointHandler {
            id: pull
            target: null
            enabled: !!page.view && !page.view.loading && !bar.editing
            property real startY: 0
            property bool armed: false
            readonly property real distance: active && armed ? Math.max(0, point.position.y - startY) : 0
            onActiveChanged: {
                if (active) {
                    startY = point.position.y
                    armed = page.view && page.view.scrollPosition.y <= 0
                } else if (armed) {
                    if (refresh.progress >= 1) {
                        page.view.reload()
                    }
                    armed = false
                }
            }
        }
        Item {
            id: refresh
            readonly property real progress: Math.min(1, pull.distance / Theme.u(110))
            anchors.horizontalCenter: parent.horizontalCenter
            y: -height + Math.min(pull.distance * 0.6, Theme.u(90))
            width: Theme.u(40)
            height: width
            visible: pull.distance > Theme.u(8)
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Theme.surface2
                border.color: Theme.border
            }
            Icon {
                anchors.centerIn: parent
                name: "restart"
                size: 20
                rotation: refresh.progress * 270
                color: refresh.progress >= 1 ? Theme.accent : Theme.textPrimary
            }
        }
    }

    // Hide the address bar while reading down a page; show it again on the
    // way back up or at the top.
    property real lastScrollY: 0
    Connections {
        target: page.view
        function onScrollPositionChanged() {
            const y = page.view.scrollPosition.y
            const dy = y - page.lastScrollY
            if (y <= 0 || dy < -Theme.u(12)) {
                page.barHidden = false
            } else if (dy > Theme.u(12) && !bar.editing && !page.finding) {
                page.barHidden = true
            }
            if (Math.abs(dy) > Theme.u(12) || y <= 0) {
                page.lastScrollY = y
            }
        }
        function onUrlChanged() { page.barHidden = false }
    }

    // The status bar's strip, behind the shell's status row.
    Rectangle {
        visible: !page.fullScreen
        width: parent.width
        height: Theme.topInset
        color: page.privateMode ? "#1c1608" : Theme.bgApp
    }

    // A blank tab: shortcuts and where you left off.
    NewTabPage {
        x: viewport.x
        y: viewport.y
        width: viewport.width
        height: viewport.height
        visible: !page.fullScreen && !bar.editing && !!page.view && !page.privateMode
                 && (page.view.url.toString() === "" || page.view.url.toString() === "about:blank")
        privateMode: page.privateMode
        onOpened: (u) => page.open(u)
        onAllTabs: page.showTabs()
    }

    Suggestions {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.bottom
        anchors.bottom: toolbar.top
        visible: bar.editing
        filter: bar.text
        privateMode: page.privateMode
        onPicked: (u) => { page.open(u); bar.cancel() }
    }

    AddressBar {
        id: bar
        property real offset: page.barHidden || page.fullScreen ? height : 0
        Behavior on offset { NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        anchors.left: parent.left
        anchors.right: parent.right
        y: Theme.topInset - offset
        height: implicitHeight
        url: page.view ? page.view.url : ""
        loading: !!page.view && page.view.loading
        progress: page.view ? page.view.loadProgress : 0
        privateMode: page.privateMode
        onSubmitted: (t) => page.open(t)
        onShieldClicked: shieldSheet.open = true
        onReloadClicked: page.view.reload()
        onStopClicked: page.view.stop()
    }

    Toolbar {
        id: toolbar
        property real offset: page.barHidden || page.fullScreen || bar.editing ? height : 0
        Behavior on offset { NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
        anchors.left: parent.left
        anchors.right: parent.right
        y: parent.height - height + offset
        height: implicitHeight
        visible: !page.finding
        canGoBack: !!page.view && page.view.canGoBack
        canGoForward: !!page.view && page.view.canGoForward
        tabCount: page.tabs.count
        privateMode: page.privateMode
        onBackClicked: page.view.goBack()
        onForwardClicked: page.view.goForward()
        onNewTabClicked: page.newTab(page.privateMode)
        onTabsClicked: page.showTabs()
        onMenuClicked: menuSheet.open = true
    }

    FindBar {
        id: findBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: page.finding
        view: page.view
        onDone: page.finding = false
    }

    // Toasts: a short line over the address bar.
    Rectangle {
        id: toastBox
        property bool shown: false
        anchors.horizontalCenter: parent.horizontalCenter
        y: toolbar.y - height - Theme.u(12)
        width: Math.min(parent.width - Theme.u(32), toastLabel.implicitWidth + Theme.u(32))
        height: Theme.u(44)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface2
        border.color: Theme.border
        opacity: shown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Label { id: toastLabel; anchors.centerIn: parent; size: 15; weight: 500; elide: Text.ElideRight; width: Math.min(implicitWidth, parent.width - Theme.u(32)) }
        Timer { id: toastTimer; interval: 2600; onTriggered: toastBox.shown = false }
    }
    Connections {
        target: Downloads
        function onFinished(fileName, ok) {
            page.toast(ok ? qsTr("%1 is in Downloads").arg(fileName) : qsTr("%1 did not download").arg(fileName))
        }
    }

    // The page's own text selection, with the Wild.Ui toolbar.
    Rectangle {
        id: selectionBar
        property var view: null
        property var request: null
        function show(v, r) {
            view = v
            request = r
            const b = r.selectionBounds
            x = Math.max(Theme.u(8), Math.min(page.width - width - Theme.u(8), b.x + b.width / 2 - width / 2))
            y = Theme.topInset + Math.max(Theme.u(8), b.y - height - Theme.u(12))
            visible = true
        }
        visible: false
        z: 5
        height: Theme.u(44)
        width: selRow.width
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface2
        border.color: Theme.border
        Row {
            id: selRow
            Repeater {
                model: [
                    { text: qsTr("Cut"), action: WebEngineView.Cut, flag: TouchSelectionMenuRequest.Cut },
                    { text: qsTr("Copy"), action: WebEngineView.Copy, flag: TouchSelectionMenuRequest.Copy },
                    { text: qsTr("Paste"), action: WebEngineView.Paste, flag: TouchSelectionMenuRequest.Paste },
                    { text: qsTr("Select all"), action: WebEngineView.SelectAll, flag: 0 }
                ]
                delegate: Item {
                    required property var modelData
                    visible: !selectionBar.request || modelData.flag === 0
                             || (selectionBar.request.touchSelectionCommandFlags & modelData.flag)
                    width: visible ? l.implicitWidth + Theme.u(28) : 0
                    height: Theme.u(44)
                    Label { id: l; anchors.centerIn: parent; text: modelData.text; size: 15; weight: 600 }
                    Pressable {
                        anchors.fill: parent
                        onClicked: {
                            selectionBar.view.triggerWebAction(modelData.action)
                            selectionBar.visible = modelData.action === WebEngineView.SelectAll
                        }
                    }
                }
            }
        }
        Connections {
            target: selectionBar.view
            function onScrollPositionChanged() { selectionBar.visible = false }
            function onUrlChanged() { selectionBar.visible = false }
        }
    }

    MenuSheet {
        id: menuSheet
        browser: page
        view: page.view
        onClosed: open = false
    }

    ShieldSheet {
        id: shieldSheet
        view: page.view
        onClosed: open = false
    }

    PermissionFlow {
        id: permissions
    }

    // Long-press on a link or picture.
    SheetFrame {
        id: contextSheet
        property var request: null
        property var view: null
        function show(v, r) {
            if (r.linkUrl.toString().length === 0 && r.mediaType !== ContextMenuRequest.MediaTypeImage) {
                return
            }
            view = v
            request = r
            open = true
        }
        onClosed: open = false
        Label {
            width: parent.width
            text: contextSheet.request ? (contextSheet.request.linkUrl.toString() || contextSheet.request.mediaUrl.toString()) : ""
            size: 14
            color: Theme.textSecondary
            elide: Text.ElideMiddle
        }
        ListGroup {
            width: parent.width
            ListRow {
                visible: !!contextSheet.request && contextSheet.request.linkUrl.toString().length > 0
                title: qsTr("Open in new tab"); icon: "plus"; chevron: false
                onClicked: { page.tabs.newTab(contextSheet.request.linkUrl); contextSheet.open = false }
            }
            ListRow {
                visible: !!contextSheet.request && contextSheet.request.linkUrl.toString().length > 0
                title: qsTr("Open in private tab"); icon: "eyeOff"; chevron: false
                onClicked: { const u = contextSheet.request.linkUrl; page.privateMode = true; privateTabs.newTab(u); contextSheet.open = false }
            }
            ListRow {
                visible: !!contextSheet.request && contextSheet.request.linkUrl.toString().length > 0
                title: qsTr("Copy link"); icon: "link"; chevron: false
                onClicked: { Web.copy(contextSheet.request.linkUrl.toString()); contextSheet.open = false; page.toast(qsTr("Link copied")) }
            }
            ListRow {
                visible: !!contextSheet.request && contextSheet.request.linkUrl.toString().length > 0
                title: qsTr("Download link"); icon: "download"; chevron: false
                onClicked: { contextSheet.view.triggerWebAction(WebEngineView.DownloadLinkToDisk); contextSheet.open = false }
            }
            ListRow {
                visible: !!contextSheet.request && contextSheet.request.mediaType === ContextMenuRequest.MediaTypeImage
                title: qsTr("Save picture"); icon: "download"; chevron: false
                onClicked: { contextSheet.view.triggerWebAction(WebEngineView.DownloadMediaToDisk); contextSheet.open = false }
            }
        }
    }

    // alert(), confirm() and prompt() from the page.
    SheetFrame {
        id: dialogSheet
        property var request: null
        function show(r) { request = r; answer.text = r.defaultText; open = true }
        dismissable: false
        Label {
            width: parent.width
            text: dialogSheet.request ? qsTr("%1 says").arg(Web.host(dialogSheet.request.securityOrigin)) : ""
            size: 14
            color: Theme.textSecondary
        }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            maximumLineCount: 12
            elide: Text.ElideRight
            text: dialogSheet.request ? dialogSheet.request.message : ""
            size: 17
        }
        TextField {
            id: answer
            width: parent.width
            visible: !!dialogSheet.request && dialogSheet.request.type === JavaScriptDialogRequest.DialogTypePrompt
        }
        Button {
            width: parent.width
            text: qsTr("OK")
            style: "primary"
            onClicked: { dialogSheet.request.dialogAccept(answer.text); dialogSheet.open = false }
        }
        Button {
            width: parent.width
            visible: !!dialogSheet.request && dialogSheet.request.type !== JavaScriptDialogRequest.DialogTypeAlert
            text: qsTr("Cancel")
            style: "secondary"
            onClicked: { dialogSheet.request.dialogReject(); dialogSheet.open = false }
        }
    }

    // A site asking for a user name and password (HTTP authentication).
    SheetFrame {
        id: authSheet
        property var request: null
        function show(r) { request = r; user.text = ""; pass.text = ""; open = true }
        onClosed: { if (request) request.dialogReject(); open = false }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: authSheet.request ? qsTr("Sign in to %1").arg(Web.host(authSheet.request.url)) : ""
            size: 20
            weight: 600
        }
        TextField { id: user; width: parent.width; placeholder: qsTr("User name"); inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText }
        TextField { id: pass; width: parent.width; placeholder: qsTr("Password"); echoMode: TextInput.Password }
        Button {
            width: parent.width
            text: qsTr("Sign in")
            style: "primary"
            onClicked: { const r = authSheet.request; authSheet.request = null; r.dialogAccept(user.text, pass.text); authSheet.open = false }
        }
    }

    FilePickerSheet {
        id: filePicker
    }

    ShareSheet {
        id: share
        anchors.fill: parent
        title: page.view ? page.view.title : ""
        subtitle: page.view ? Web.displayHost(page.view.url) : ""
        onClosed: open = false
        onCopyPicked: { Web.copy(page.view.url.toString()); open = false; page.toast(qsTr("Link copied")) }
        onSaveToFilesPicked: page.savePdf()
        onPrintPicked: page.savePdf()
        onStripToggled: (on) => stripMetadata = on
    }
    function sharePage() {
        share.open = true
    }
    // There is no print service on the phone; Print and Save to Files both
    // save the page as a PDF in Downloads.
    function savePdf() {
        share.open = false
        const name = (view.title || Web.displayHost(view.url)).replace(/[\/\\:*?"<>|]/g, " ").trim().slice(0, 80) || "page"
        const path = Downloads.folder() + "/" + name + ".pdf"
        view.printToPdf(path)
        toast(qsTr("Saving %1.pdf in Downloads").arg(name))
    }
}
