import QtQuick
import Wild.Ui
import WildSettings.Backend

// One page of the Settings tree ("Settings: every menu" board): the page's
// rows, in cards under their headers, drawn as the board draws them. Values
// come from TreeStore. A row that opens a page with its own screen (Wi-Fi
// networks, Wallpaper and style, the lock screen, live lists of apps or
// devices) opens that screen instead.
Page {
    id: page
    property string key
    readonly property var pageData: TreeStore.pages[key] || { title: TreeStore.liveTitles[key] || "", rows: [] }
    title: pageData.title

    // The board's pages that have their own screen, or a live list in place
    // of the board's sample rows.
    readonly property var screens: TreeStore.screens

    readonly property var buttons: TreeStore.buttons
    function press(label) {
        const b = buttons[label]
        if (typeof b === "function") b()
        // "tree:KEY" is one of TreeStore's live pages, not a screen of its own.
        else if (typeof b === "string" && b.startsWith("tree:")) pageStack.push(Qt.resolvedUrl("TreePage.qml"), { key: b.slice(5) })
        else if (b !== undefined) pageStack.push(Qt.resolvedUrl(b), {})
    }
    // Rows that would do nothing here: a link to a screen this phone does not
    // have (fingerprint, until a sensor works), a button with no action, or
    // a value that is only the board's sample.
    function shown(row) {
        if (TreeStore.rowAbsent(row)) return false
        if (row[0] === "val" || row[0] === "meter") return TreeStore.shownValue(key, row)
        if (row[0] === "link" && row[3] === "FingerprintSettings.dc.html") return Fingerprint.available
        if (row[0] === "link") return screens[row[3]] !== undefined
        if (row[0] === "btn") return buttons[row[1]] !== undefined
        return true
    }

    Connections {
        target: TreeStore
        enabled: page.visible
        function onPageRequested(what) {
            if (what === "admin-access") {
                page.adminStep = "confirm"
                return
            }
            if (what.startsWith("lock:")) {
                pageStack.push(Qt.resolvedUrl("ChangePinPage.qml"), { to: what.slice(5) })
                return
            }
            if (what.startsWith("entry:")) {
                page.open(what)
                return
            }
            if (what === "mobile-networks") {
                pageStack.push(Qt.resolvedUrl("MobileNetworksPage.qml"), {})
                return
            }
            if (what.startsWith("sim-")) {
                page.simPin(what)
                return
            }
            if (what !== "privatedns-host") return
            const p = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                title: qsTr("Private DNS provider"), text: Protection.privateDnsHost,
                placeholder: "dns.example.com", allowEmpty: false,
                note: qsTr("The provider's host name. Every name the phone looks up goes to it, encrypted."),
                hints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly })
            p.saved.connect(t => Protection.setPrivateDns("host", t))
        }
    }

    // Turning on Administrator access: what it means, then the PIN.
    property string adminStep: ""
    overlay: [
        ConfirmSheet {
            open: page.adminStep === "confirm"
            title: qsTr("Turn on administrator access?")
            body: qsTr("sudo will work for your account, in Terminal and over SSH, and asks for your PIN each time. Anything run with it can change or break the system, read every app's data, and turn off the phone's protections. Only turn this on if you know you need it.")
            confirmText: qsTr("Turn on")
            cancelText: qsTr("Not now")
            onConfirmed: page.adminStep = "pin"
            onCancelled: page.adminStep = ""
        },
        PinSheet {
            open: page.adminStep === "pin"
            reason: qsTr("Enter your PIN to turn on administrator access.")
            onClosed: if (page.adminStep === "pin") page.adminStep = ""
            onUnlockedWith: (pin) => {
                page.adminStep = ""
                Protection.setAdminAccess(true, pin)
            }
        }
    ]

    // The SIM's PIN asked for before the SIM lock changes, to change it, or
    // to unlock a SIM that asks for it (its PUK and a new PIN once blocked).
    // ModemManager checks what is typed; a wrong PIN comes back in the note.
    readonly property bool mobilePage: ["sim", "sims", "simpin", "nettype", "apn", "datalimit", "alerts"].indexOf(key) >= 0
    property string pinError: ""
    Component.onCompleted: if (mobilePage) Mobile.clearError()

    function askPin(title, note, saveText, isPuk, then) {
        const e = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
            title: title, note: note, saveText: saveText, secret: true, allowEmpty: false, hints: Qt.ImhDigitsOnly })
        e.saved.connect(v => {
            if (isPuk ? !/^[0-9]{8}$/.test(v) : !/^[0-9]{4,8}$/.test(v)) {
                page.pinError = isPuk ? qsTr("A PUK is 8 digits") : qsTr("A SIM PIN is 4 to 8 digits")
                return
            }
            page.pinError = ""
            // After the field's page has gone back.
            Qt.callLater(() => then(v))
        })
    }
    function triesNote(n) {
        return n === 1 ? qsTr("1 try left before the SIM is blocked.") : n > 0 ? qsTr("%1 tries left.").arg(n) : ""
    }
    function simPin(what) {
        Mobile.clearError()
        page.pinError = ""
        const tries = triesNote(Mobile.pinRetries)
        if (what === "sim-lock-on" || what === "sim-lock-off") {
            const on = what === "sim-lock-on"
            askPin(qsTr("SIM PIN"),
                   (on ? qsTr("The SIM's PIN will be asked for each time the phone starts. Your carrier gives you the PIN with the SIM.")
                       : qsTr("The SIM will no longer ask for its PIN when the phone starts.")) + " " + tries,
                   on ? qsTr("Lock SIM") : qsTr("Turn off"), false, pin => Mobile.setSimLock(on, pin))
        } else if (what === "sim-change") {
            askPin(qsTr("Current SIM PIN"), tries, qsTr("Next"), false, old =>
                askPin(qsTr("New SIM PIN"), qsTr("4 to 8 digits."), qsTr("Next"), false, pin =>
                    askPin(qsTr("New SIM PIN again"), "", qsTr("Change PIN"), false, again => {
                        if (again === pin) Mobile.changePin(old, pin)
                        else page.pinError = qsTr("The new PINs did not match, so the PIN was not changed")
                    })))
        } else if (what === "sim-unlock" && Mobile.lock === "puk") {
            askPin(qsTr("PUK"), qsTr("The SIM is blocked after too many wrong PINs. Its PUK is on the card the SIM came on, or from your carrier.")
                   + " " + triesNote(Mobile.pukRetries), qsTr("Next"), true, puk =>
                askPin(qsTr("New SIM PIN"), qsTr("4 to 8 digits."), qsTr("Unlock"), false, pin => Mobile.unlockWithPuk(puk, pin)))
        } else if (what === "sim-unlock") {
            askPin(qsTr("SIM PIN"), tries, qsTr("Unlock"), false, pin => Mobile.unlock(pin))
        }
    }

    // A time to pick (TreeStore.extraRows): "time:KEY:HH.MM", the default.
    readonly property var halfHours: {
        const out = []
        for (let m = 0; m < 24 * 60; m += 30) {
            const v = String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0")
            out.push({ value: v, label: v })
        }
        return out
    }

    function open(target) {
        if (target.startsWith("time:")) {
            const parts = target.split(":")
            const key = parts[1]
            const p = pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                title: TreeStore.timeTitle(key), options: halfHours, current: TreeStore.timeValue(target) })
            p.picked.connect(v => TreeStore.setTime(key, v))
            return
        }
        const entry = TreeStore.entries[target]
        if (entry !== undefined) {
            const e = pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                title: entry.title, text: entry.text(), placeholder: entry.placeholder, note: entry.note, hints: entry.hints })
            e.saved.connect(v => entry.save(v))
            return
        }
        if (TreeStore.openScreen(pageStack, target)) return
        const p = TreeStore.pages[target]
        if (p === undefined) return
        // A board page that only links to a built screen (Wallpaper and
        // style) opens that screen, not a page with one button on it.
        if (p.rows.length === 1 && p.rows[0][0] === "link" && TreeStore.openScreen(pageStack, p.rows[0][3])) return
        pageStack.push(Qt.resolvedUrl("TreePage.qml"), { key: target })
    }

    // Rows grouped into cards: a header starts a new card.
    readonly property var blocks: {
        const out = []
        let b = { header: "", rows: [] }
        const live = TreeStore.liveRows(key)
        for (const row of (live !== undefined ? live : pageData.rows).concat(TreeStore.extraRows(key))) {
            if (row[0] === "hdr") {
                if (b.rows.length) out.push(b)
                b = { header: row[1], rows: [] }
            } else if (shown(row)) {
                b.rows.push(row)
            }
        }
        if (b.rows.length) out.push(b)
        return out
    }

    Gap { size: 16 }

    Note {
        visible: page.mobilePage && text.length > 0
        gap: 0
        bottomPadding: Theme.u(12)
        text: page.pinError.length > 0 ? page.pinError : Mobile.error
        color: Theme.privacyOn
    }

    Repeater {
        model: page.blocks
        Column {
            id: block
            required property var modelData
            required property int index
            x: Theme.u(16)
            width: page.width - Theme.u(32)

            Text {
                visible: block.modelData.header !== ""
                topPadding: Theme.u(block.index === 0 ? 4 : 20)
                bottomPadding: Theme.u(8)
                leftPadding: Theme.u(6)
                text: block.modelData.header
                color: Theme.textSecondary
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(15)
                font.weight: Theme.weight(Font.DemiBold)
            }
            Item {
                visible: block.modelData.header === "" && block.index > 0
                width: 1
                height: Theme.u(12)
            }
            // Each row draws its own slab; 3 points between them.
            Item {
                visible: block.modelData.rows.length > 0
                width: parent.width
                height: rows.height
                Column {
                    id: rows
                    x: Theme.u(18)
                    width: parent.width - Theme.u(36)
                    spacing: Theme.u(3)
                    Repeater {
                        model: block.modelData.rows
                        TreeRow {
                            required property var modelData
                            required property int index
                            width: rows.width
                            row: modelData
                            pageKey: page.key
                            first: index === 0
                            last: index === block.modelData.rows.length - 1
                            onOpen: (target) => page.open(target)
                            onPressed: (label) => page.press(label)
                        }
                    }
                }
            }
        }
    }

    Gap { size: 24 }
}
