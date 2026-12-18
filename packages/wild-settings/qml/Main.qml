import QtQuick
import Wild.Ui
import WildSettings.Backend

AppWindow {
    id: win
    property var startArgs: []

    title: qsTr("Settings")
    textScale: Style.textScale
    // Live, so a swatch picked in Wallpaper and style recolours Settings too.
    accent: Style.accent

    readonly property var pageFiles: ({
        wifi: "InternetPage.qml", "wifi-list": "WifiPage.qml", hotspot: "HotspotPage.qml",
        devices: "DevicesPage.qml", bluetooth: "DevicesPage.qml", apps: "AppsHomePage.qml", "all-apps": "AppsPage.qml",
        "default-apps": "DefaultAppsPage.qml", notifications: "NotificationsPage.qml",
        "notification-history": "NotificationHistoryPage.qml", sound: "SoundPage.qml", modes: "ModesPage.qml",
        display: "DisplayPage.qml", style: "StylePage.qml", "style-home": "StyleHomePage.qml", "style-lock": "StyleLockPage.qml",
        privacy: "PrivacyPage.qml", location: "LocationPage.qml", passwords: "PasswordsPage.qml",
        battery: "BatteryPage.qml", storage: "StoragePage.qml", updates: "UpdatesPage.qml", backup: "BackupPage.qml",
        safety: "SafetyPage.qml", medical: "MedicalPage.qml", accessibility: "AccessibilityPage.qml",
        system: "SystemPage.qml", keyboard: "KeyboardPage.qml", gestures: "GesturesPage.qml",
        datetime: "DateTimePage.qml", reset: "ResetPage.qml", language: "LanguagePage.qml",
        about: "AboutPage.qml", legal: "LegalPage.qml", protection: "ProtectionInfoPage.qml",
        "change-pin": "ChangePinPage.qml", fingerprint: "FingerprintPage.qml",
        computer: "ComputerPage.qml"
    })
    readonly property var dedicated: ["wifi-list", "style", "style-home", "style-lock", "change-pin", "all-apps",
                                      "default-apps", "notification-history", "updates", "backup", "medical",
                                      "passwords", "legal", "protection", "language", "datetime", "reset",
                                      "fingerprint", "computer"]
    // Older page names, from the shell and from links, to the tree's keys.
    readonly property var treeNames: ({ wifi: "internet", mobile: "sim", privacy: "security", bluetooth: "bt",
                                        notifications: "notif", accessibility: "a11y" })

    function arg(args, name) {
        const i = args.indexOf(name)
        return i >= 0 && i + 1 < args.length ? args[i + 1] : ""
    }

    // Shows what the arguments ask for. On the first call the pages appear
    // without sliding; later calls (a second launch) slide in as usual.
    function open(args, first) {
        args = args || []
        if (args.indexOf("--welcome") >= 0 || args.indexOf("--welcome-if-needed") >= 0) {
            stack.replaceAll(Qt.resolvedUrl("Welcome.qml"))
            return
        }
        const appId = arg(args, "--app-info")
        const page = arg(args, "--page")
        if (first || !stack.currentItem || stack.currentItem.objectName === "welcome") {
            stack.replaceAll(Qt.resolvedUrl("HomePage.qml"))
        }
        if (appId.length > 0) {
            if (Apps.exists(appId)) {
                push(Qt.resolvedUrl("AppInfoPage.qml"), { appId: appId }, first === true)
            } else {
                push(Qt.resolvedUrl("AppsPage.qml"), {}, first === true)
            }
        } else if (page === "fingerprint") {
            // Only where the sensor works; fprintd answers a moment after
            // the start, so wait for it once.
            const go = () => push(Qt.resolvedUrl(pageFiles.fingerprint), {}, first === true)
            if (Fingerprint.available) go()
            else Fingerprint.availableChanged.connect(function once() {
                Fingerprint.availableChanged.disconnect(once)
                if (Fingerprint.available) go()
            })
        } else if (page.length > 0) {
            // A screen of its own where there is one; otherwise the page of the
            // Settings tree, by its own key or the older name.
            const tree = treeNames[page] || page
            if (pageFiles[page] !== undefined && dedicated.indexOf(page) >= 0)
                push(Qt.resolvedUrl(pageFiles[page]), {}, first === true)
            else if (TreeStore.pages[tree] !== undefined)
                push(Qt.resolvedUrl("TreePage.qml"), { key: tree }, first === true)
            else if (pageFiles[page] !== undefined)
                push(Qt.resolvedUrl(pageFiles[page]), {}, first === true)
        }
    }

    function openArgs(args) { open(args, false) }

    // One line per page shown, for tests/emu/settings.py
    // (QT_LOGGING_RULES=wild.settings.trace.info=true).
    property LoggingCategory traceCategory: LoggingCategory {
        name: "wild.settings.trace"
        defaultLogLevel: LoggingCategory.Warning
    }
    Connections {
        target: win.stack
        function onCurrentItemChanged() {
            const p = win.stack.currentItem
            if (p) console.info(win.traceCategory, "page title=\"" + p.title + "\" depth=" + win.stack.depth)
        }
    }

    // Setup is not left by Back: on its first step Back does nothing,
    // elsewhere it goes to the step before.
    readonly property bool inWelcome: !!stack.currentItem && stack.currentItem.objectName === "welcome"
    closeOnRootBack: !inWelcome
    onRootBack: if (inWelcome) stack.currentItem.previous()

    Component.onCompleted: open(startArgs, true)
}
