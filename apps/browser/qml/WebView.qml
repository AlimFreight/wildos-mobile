// SPDX-FileCopyrightText: 2014-2015 Sebastian Kügler <sebas@kde.org>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Window
import QtWebEngine
import Wild.Ui
import WildBrowser

// One tab's page. The engine side comes from KDE Angelfish's WebView.qml:
// load tracking, history, cosmetic filtering after load, certificate errors
// held for the person's decision, find in page. Everything that drew a
// Kirigami dialog now raises a signal the browsing screen answers with a
// Wild.Ui sheet.
WebEngineView {
    id: view

    required property int index
    required property var tabs
    required property url pageurl
    property bool current: false

    // Chromium here sees the panel's own pixels (1080 wide, a ratio of 1)
    // and lays pages out for a 1080 pixel window: tablet and desktop
    // layouts at a tiny size. Chrome on a Pixel 6 lays them out 412 CSS
    // pixels wide; zooming by the screen over that gives pages the same
    // width, drawn at the panel's full resolution. Chromium keeps zoom per
    // site and puts it back on navigation, so it is set again on each load.
    readonly property real phoneZoom: Math.max(1, Math.min(Screen.width, Screen.height) / 412)
    zoomFactor: phoneZoom

    // Desktop site (the menu): the page laid out at the panel's own width
    // and asked for with a desktop browser's name. The name belongs to the
    // profile all tabs share, so it is put back when this tab leaves desktop.
    property bool desktopSite: false
    readonly property real wantedZoom: desktopSite ? 1 : phoneZoom
    property string mobileAgent: ""
    onDesktopSiteChanged: {
        if (mobileAgent === "") mobileAgent = profile.httpUserAgent
        profile.httpUserAgent = desktopSite
            ? mobileAgent.replace(/\(Linux; Android [^)]*\)/, "(X11; Linux x86_64)").replace(" Mobile ", " ")
            : mobileAgent
        zoomFactor = wantedZoom
    }
    readonly property bool privateMode: tabs.privateMode

    // The handles under a text cursor or selection. Qt's own ones crash the
    // Browser on this Qt: the second tap in a text field (DuckDuckGo's
    // search box) shows a cursor handle, and the default path hands
    // qmlEngine() a null object (SIGSEGV in createTouchHandleDelegate,
    // seen 2026-11-27). A delegate of our own takes the other path. The
    // engine places it and shows or hides it; Chromium still does the
    // dragging, so this only draws.
    touchHandleDelegate: Rectangle {
        width: Theme.u(20)
        height: width
        // shapeRadius(20) is half the side, a circle; the handle stays square.
        radius: Theme.u(6)
        color: Theme.accent
    }

    // Certificate errors of the main frame waiting for the person's decision.
    property var certErrors: []
    // The page could not load over https:// after HTTPS-only upgraded it.
    property string httpsFailedHost: ""
    property string errorText: ""
    property int findIndex: 0
    property int findCount: 0
    // Sites asking for camera, microphone or location, waiting for an answer.
    property var pendingPermissions: []
    // Grants that end when the tab leaves the site ("Allow once").
    property var onceGrants: []

    signal contextMenu(var request)
    signal jsDialog(var request)
    signal authDialog(var request)
    signal fileDialog(var request)
    signal permissionAsked(var permission)
    signal selectionMenu(var request)
    signal fullScreen(bool on)
    signal measured(url u)

    profile: privateMode ? Profiles.incognito : Profiles.normal
    // A tab restored from last time loads when it is first shown, not at
    // start, so ten saved tabs do not mean ten pages loading at once.
    property bool shown: false
    function showFirstTime() {
        if (current && !shown) {
            shown = true
            url = pageurl
        }
    }
    backgroundColor: "#ffffff"
    focus: current

    // Background tabs stop running scripts after half a minute; after ten
    // they give their memory back and reload when shown. The phone's freezer
    // (D57) then has little left to stop. Chromium's own recommendation is
    // followed, so a tab playing sound is not frozen, and a tab is never
    // frozen before its first load (it would not start again).
    property int backgroundStage: 0
    property bool everLoaded: false
    lifecycleState: current || !everLoaded || backgroundStage === 0 ? WebEngineView.LifecycleState.Active
                  : backgroundStage === 1 ? Math.min(recommendedState, WebEngineView.LifecycleState.Frozen)
                  : recommendedState
    Timer {
        interval: view.backgroundStage === 0 ? 30 * 1000 : 10 * 60 * 1000
        running: !view.current && view.backgroundStage < 2
        onTriggered: view.backgroundStage++
    }
    onCurrentChanged: {
        if (current) backgroundStage = 0
        showFirstTime()
    }

    settings {
        javascriptEnabled: Settings.javascript
        errorPageEnabled: true
        touchIconsEnabled: false
        showScrollBars: false
        screenCaptureEnabled: false
        fullScreenSupportEnabled: true
        pluginsEnabled: false
        localContentCanAccessRemoteUrls: false
        localContentCanAccessFileUrls: false
        dnsPrefetchEnabled: false
        hyperlinkAuditingEnabled: false
        webRTCPublicInterfacesOnly: true
        javascriptCanAccessClipboard: false
        javascriptCanPaste: false
        playbackRequiresUserGesture: true
        readingFromCanvasEnabled: true
        forceDarkMode: false
    }

    // The fingerprinting script runs before the page's own, on every frame,
    // unless the site's shield is down or the setting is off.
    function scriptsFor(u) {
        if (!Settings.fingerprinting || !Shield.isUp(Web.host(u))) {
            return []
        }
        return [{
            name: "wild-privacy",
            sourceCode: Web.privacyScript,
            injectionPoint: WebEngineScript.DocumentCreation,
            worldId: WebEngineScript.MainWorld,
            runsOnSubFrames: true
        }]
    }
    // Set once the view exists; a binding is read during construction,
    // before QtWebEngine has a page to hold the scripts, and crashes.
    Component.onCompleted: {
        userScripts.collection = scriptsFor(pageurl)
        showFirstTime()
    }

    onNavigationRequested: (request) => {
        if (request.isMainFrame) {
            userScripts.collection = scriptsFor(request.url)
        }
    }

    onLoadingChanged: (loadRequest) => {
        if (zoomFactor !== wantedZoom) zoomFactor = wantedZoom
        if (loadRequest.status === WebEngineView.LoadStartedStatus) {
            if (certErrors.length > 0 && loadRequest.url.toString() !== certErrors[0].url.toString()) {
                rejectCertificateErrors()
            }
            httpsFailedHost = ""
            errorText = ""
            endOnceGrants()
        } else if (loadRequest.status === WebEngineView.LoadSucceededStatus) {
            everLoaded = true
            Web.measure("loaded " + Web.host(loadRequest.url) + " blocked " + Shield.blocked(Web.host(loadRequest.url)))
            view.measured(loadRequest.url)
            if (!privateMode) {
                Storage.addToHistory(view.url.toString(), view.title)
            }
            applyCosmeticFilters()
        } else if (loadRequest.status === WebEngineView.LoadFailedStatus) {
            const host = Web.host(loadRequest.url)
            if (loadRequest.url.toString().startsWith("https:") && Shield.upgraded(host)
                    && loadRequest.errorDomain !== WebEngineView.NoErrorDomain
                    && loadRequest.errorCode !== -3) {
                httpsFailedHost = host
            }
            errorText = loadRequest.errorString
            Web.measure("failed " + Web.host(loadRequest.url) + " " + loadRequest.errorString)
            view.measured(loadRequest.url)
        }
    }

    onTitleChanged: tabs.setTitle(index, title)
    onUrlChanged: if (url.toString().length > 0) tabs.setUrl(index, url)

    // Element hiding, as in Angelfish: the page's ids and classes go to the
    // engine, which answers with the selectors to hide. Collected in an
    // isolated world so the page cannot see or tamper with it.
    function applyCosmeticFilters() {
        if (!Settings.blockAds || !Shield.isUp(Web.host(url))) {
            return
        }
        const collect = `(() => {
            const ids = new Set(), classes = new Set();
            for (const e of document.querySelectorAll("[id]")) ids.add(e.id);
            for (const e of document.querySelectorAll("[class]"))
                for (const c of e.classList) classes.add(c);
            return [Array.from(ids).slice(0, 4000), Array.from(classes).slice(0, 4000)];
        })()`
        const pageUrl = url
        runJavaScript(collect, WebEngineScript.ApplicationWorld, (found) => {
            if (!found || pageUrl !== url) {
                return
            }
            const selectors = Shield.cosmeticFilters(pageUrl, found[1], found[0])
            if (selectors.length > 0) {
                const css = selectors.join(",\n") + " { display: none !important; }"
                runJavaScript(`(() => {
                    const s = document.createElement("style");
                    s.textContent = ${JSON.stringify(css)};
                    (document.head || document.documentElement).appendChild(s);
                })()`, WebEngineScript.ApplicationWorld)
            }
            const script = Shield.injectedScript(pageUrl)
            if (script.length > 0) {
                runJavaScript(script, WebEngineScript.MainWorld)
            }
        })
    }

    onNewWindowRequested: (request) => {
        // Pages open new tabs only when the person tapped something;
        // pop-ups opened by scripts on their own are dropped.
        if (request.userInitiated) {
            tabs.newTab(request.requestedUrl)
        }
    }

    onCertificateError: (error) => {
        if (!error.isMainFrame) {
            error.rejectCertificate()
            return
        }
        error.defer()
        certErrors = [...certErrors, error]
    }
    function resolveCertificateError(accept) {
        if (certErrors.length === 0) {
            return
        }
        const [error, ...rest] = certErrors
        certErrors = rest
        if (accept) {
            error.acceptCertificate()
        } else {
            error.rejectCertificate()
        }
    }
    function rejectCertificateErrors() {
        const errors = certErrors
        certErrors = []
        errors.forEach(error => error.rejectCertificate())
    }

    onFindTextFinished: (result) => {
        findIndex = result.activeMatch
        findCount = result.numberOfMatches
    }

    onContextMenuRequested: (request) => {
        request.accepted = true
        view.contextMenu(request)
    }
    onTouchSelectionMenuRequested: (request) => {
        request.accepted = true
        view.selectionMenu(request)
    }
    onJavaScriptDialogRequested: (request) => {
        request.accepted = true
        view.jsDialog(request)
    }
    onAuthenticationDialogRequested: (request) => {
        request.accepted = true
        view.authDialog(request)
    }
    onFileDialogRequested: (request) => {
        request.accepted = true
        view.fileDialog(request)
    }
    onColorDialogRequested: (request) => {
        request.accepted = false
    }
    onFullScreenRequested: (request) => {
        request.accept()
        view.fullScreen(request.toggleOn)
    }

    // Permissions: notifications, the clipboard, local fonts and screen
    // capture are refused without asking (fonts and the clipboard are
    // fingerprinting and snooping routes; notifications start off and are
    // turned on from the site's shield sheet). Camera, microphone and
    // location are asked about, site by site, then through the phone's own
    // prompt.
    onPermissionRequested: (permission) => {
        switch (permission.permissionType) {
        case WebEnginePermission.PermissionType.Geolocation:
        case WebEnginePermission.PermissionType.MediaAudioCapture:
        case WebEnginePermission.PermissionType.MediaVideoCapture:
        case WebEnginePermission.PermissionType.MediaAudioVideoCapture:
            pendingPermissions = [...pendingPermissions, permission]
            view.permissionAsked(permission)
            break
        default:
            permission.deny()
        }
    }

    function grantOnce(permission) {
        permission.grant()
        onceGrants = [...onceGrants, permission]
    }
    function endOnceGrants() {
        for (const p of onceGrants) {
            p.reset()
        }
        onceGrants = []
    }
    Component.onDestruction: endOnceGrants()
}
