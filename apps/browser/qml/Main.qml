// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Wild.Ui
import WildBrowser

// Browser's window. The browsing screen is the stack's first page; tabs,
// bookmarks, history, downloads and settings are pushed over it.
AppWindow {
    id: win
    title: qsTr("Browser")
    color: Theme.bgApp
    initialPage: Component { BrowserPage {} }
    property bool drawn: false
    onFrameSwapped: if (!drawn) { drawn = true; Web.measure("first-frame") }
    // Back on the browsing screen goes back in the page's history first; it
    // closes Browser only when there is nothing to go back to.
    closeOnRootBack: false
    onRootBack: {
        const page = stack.pages[0]
        if (!page || !page.goBack()) {
            win.close()
        }
    }
}
