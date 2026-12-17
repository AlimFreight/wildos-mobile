// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// Browser's settings (Browser board, Settings): the search engine on a row
// of its own, then Privacy and security, Sites, the filter lists and Other.
// Only what Browser does is here; the board's passwords, forms, Safe
// Browsing and translation have nothing behind them on the phone.
Page {
    id: page
    property var browser
    title: qsTr("Settings")

    readonly property var engine: Settings.searchEngines.find(e => e.id === Settings.searchEngine) || { name: "" }

    component Group: ListGroup {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.u(16); anchors.rightMargin: Theme.u(16)
    }
    component Heading: Column {
        property alias text: header.text
        anchors.left: parent.left
        Gap { size: 22 }
        SectionHeader { id: header; x: Theme.u(22) }
        Gap { size: 8 }
    }

    Gap { size: 8 }
    Group {
        ListRow {
            title: qsTr("Search engine")
            value: page.engine.name
            icon: "search"
            onClicked: page.browser.pageStack.push(engines)
        }
    }

    Heading { text: qsTr("Privacy and security") }
    Group {
        ListRow {
            title: qsTr("Block ads and trackers")
            subtitle: qsTr("On every site unless you lower its shield")
            icon: "shield"; chevron: false; interactive: false
            Switch { checked: Settings.blockAds; onToggled: (on) => Settings.blockAds = on }
        }
        ListRow {
            title: qsTr("Third-party cookies")
            subtitle: Settings.blockThirdPartyCookies ? qsTr("Blocked") : qsTr("Allowed")
            icon: "eyeOff"; chevron: false; interactive: false
            Switch { checked: Settings.blockThirdPartyCookies; onToggled: (on) => Settings.blockThirdPartyCookies = on }
        }
        ListRow {
            title: qsTr("HTTPS only")
            subtitle: qsTr("Asks before opening a site over an insecure connection")
            icon: "lock"; chevron: false; interactive: false
            Switch { checked: Settings.httpsOnly; onToggled: (on) => Settings.httpsOnly = on }
        }
        ListRow {
            title: qsTr("Fingerprinting protection")
            subtitle: qsTr("Pages see what most phones look like")
            icon: "person"; chevron: false; interactive: false
            Switch { checked: Settings.fingerprinting; onToggled: (on) => Settings.fingerprinting = on }
        }
        ListRow {
            title: qsTr("Clear browsing data")
            subtitle: qsTr("History, cookies and site data")
            icon: "trash"; chevron: false
            onClicked: confirm.open = true
        }
    }

    Heading { text: qsTr("Sites") }
    Group {
        ListRow {
            title: qsTr("JavaScript")
            subtitle: qsTr("Most sites need it")
            icon: "text"; chevron: false; interactive: false
            Switch { checked: Settings.javascript; onToggled: (on) => Settings.javascript = on }
        }
    }

    Heading { text: qsTr("Filter lists") }
    Group {
        ListRow {
            title: FilterLists.names.join(" and ") || qsTr("No lists")
            subtitle: (Shield.ready ? qsTr("%n rules", "", Shield.ruleCount) : qsTr("Loading"))
                      + (FilterLists.published.getTime ? qsTr(", published %1").arg(FilterLists.published.toLocaleDateString(Qt.locale(), Locale.ShortFormat)) : "")
            icon: "shield"; chevron: false; interactive: false
        }
        ListRow {
            title: FilterLists.busy ? qsTr("Checking") : qsTr("Check for new lists")
            subtitle: !FilterLists.updatable ? qsTr("This build of Browser cannot update its lists")
                      : FilterLists.status.length > 0 ? FilterLists.status
                      : FilterLists.lastChecked.getTime ? qsTr("Last checked %1").arg(FilterLists.lastChecked.toLocaleString(Qt.locale(), Locale.ShortFormat))
                      : qsTr("From Wild OS, signed, about once a week")
            icon: "restart"; chevron: false
            interactive: FilterLists.updatable && !FilterLists.busy
            onClicked: FilterLists.update()
        }
    }

    Heading { text: qsTr("Other") }
    Group {
        ListRow {
            title: qsTr("Reopen tabs when Browser starts")
            icon: "apps"; chevron: false; interactive: false
            Switch { checked: Settings.restoreTabs; onToggled: (on) => Settings.restoreTabs = on }
        }
        ListRow {
            title: qsTr("About Browser")
            subtitle: qsTr("Version %1, built on Chromium %2").arg(Qt.application.version).arg(Profiles.chromiumVersion)
            icon: "info"; chevron: false; interactive: false
        }
    }

    Gap { size: 14 }
    Label {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Theme.u(22); anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 13
        text: qsTr("Based on KDE Angelfish (GPL) and Brave's adblock-rust (MPL 2.0). Browser sends nothing about you to Wild OS or anyone else; the only thing it fetches on its own is the filter lists, from Wild OS.")
    }

    // The search engines, each with what it keeps.
    Component {
        id: engines
        Page {
            title: qsTr("Search engine")
            Gap { size: 8 }
            ListGroup {
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Theme.u(16); anchors.rightMargin: Theme.u(16)
                Repeater {
                    model: Settings.searchEngines
                    delegate: ListRow {
                        required property var modelData
                        title: modelData.name
                        subtitle: modelData.note
                        chevron: false
                        onClicked: Settings.searchEngine = modelData.id
                        Icon {
                            visible: Settings.searchEngine === modelData.id
                            name: "check"
                            size: 20
                            color: Theme.accent
                        }
                    }
                }
            }
        }
    }

    overlay: ConfirmSheet {
        id: confirm
        anchors.fill: parent
        open: false
        title: qsTr("Clear browsing data?")
        body: qsTr("Browser's history on this phone is forgotten, and sites sign you out and forget your settings. Bookmarks stay.")
        confirmText: qsTr("Clear")
        destructive: true
        onConfirmed: {
            Storage.clearHistory()
            Profiles.clearBrowsingData()
            open = false
        }
        onCancelled: open = false
    }
}
