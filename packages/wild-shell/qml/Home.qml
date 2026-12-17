import QtQuick
import WildShell
import WildShell.Backend
import "homedefaults.js" as Defaults

// Home (Home board), arranged as Android's launcher is (measured on a
// OnePlus 6T, docs/gestures.md) to the Home board and build brief: the
// at-a-glance line at the top of page one, pages of a 4 x 4 grid (5 x 5 in
// Customise home) anchored to the bottom, and the dock of unlabelled apps
// under it, the same on every page. No search on home, as on GrapheneOS:
// it is at the top of All apps. Swipe up for All apps, sideways
// between pages. Press and hold an app for its menu (LongPress board); keep
// holding and move to drag it: the page shrinks to a card, the cell it will
// land in is outlined, an app in that cell moves to the nearest free one,
// and "Remove" at the top takes it off home. The arrangement is kept in
// ~/.config/wildos/home.conf (HomeLayout).
Item {
    id: home
    property var shell
    property bool editing: false
    // The app whose long-press menu is open, for the state trace.
    readonly property string menuApp: menu.appKey
    readonly property bool dense: Style.homeSize === "dense"

    PreviewData { id: preview }


    // What the widgets have to show. Weather and timers have no source on
    // the phone yet, so they only appear with preview data (D-log).
    // Favourites are the people starred in Contacts; that widget and Music
    // stay on home with nothing in them, as a way into Contacts and Music.
    readonly property var weather: preview.weather
    readonly property var favourites: preview.on ? preview.favourites : Favourites.people
    readonly property var timer: preview.timer
    readonly property bool hasMedia: Media.available || preview.media !== null
    function widgetOn(id) { return HomeLayout.widgets.indexOf(id) >= 0 }
    readonly property bool showWeather: widgetOn("weather") && weather !== null
    readonly property bool showFavourites: widgetOn("favourites")
    readonly property bool showMedia: widgetOn("media")
    readonly property bool showTimer: widgetOn("timer") && timer !== null

    // Geometry in design points (390 wide).
    readonly property real headerTop: 52
    readonly property real widgetsTop: 168
    readonly property real tilesHeight: (showWeather || showFavourites) ? 132 + 12 : 0
    readonly property real mediaTop: widgetsTop + tilesHeight
    readonly property real widgetsBottom: (tilesHeight > 0 || showMedia) ? mediaTop + (showMedia ? 76 + 12 : 0) - 12 : 148
    readonly property int cols: dense ? 5 : 4
    readonly property int gridRows: dense ? 5 : 4
    readonly property real iconDesign: dense ? 50 : 60
    readonly property real labelSize: dense ? 11 : 13
    readonly property real gridSide: 8
    readonly property real cellW: (390 - 2 * gridSide) / cols
    // An app button: icon, label and their padding (Home board).
    readonly property real buttonH: 6 + iconDesign + 8 + Math.round(labelSize * 1.25) + 6
    readonly property real rowGap: 8
    readonly property real designHeight: height / Theme.scale
    // From the bottom up (Home board): the home indicator, the dock 22
    // above it, the grid 18 above the dock, its rows 8 apart.
    readonly property real dockH: 6 + iconDesign + 6
    readonly property real dockTop: designHeight - 8 - 5 - 22 - dockH
    readonly property real gridBottom: dockTop - 18
    readonly property real dotsY: gridBottom + 6
    // Where page one's grid starts, in screen pixels, for the emulator tests.
    readonly property int gridTopPx: Math.round(Theme.u(gridTop(0)))
    function gridTop(page) { return gridBottom - gridRows * buttonH - (gridRows - 1) * rowGap }
    function rows(page) { return gridRows }
    function cellH(page) { return buttonH + rowGap }
    function capacity(page) { return rows(page) * cols }
    // The grid keeps its rows over the dock; on the first page the widgets
    // can reach down into the top ones (Favourites and Music together do on
    // the Pixel), and those cells take no apps, as on Android.
    readonly property int coveredRows: Math.max(0, Math.min(gridRows,
        Math.ceil((widgetsBottom + 12 - gridTop(0) + rowGap / 2) / cellH(0))))
    // A widget added or gone: apps under it move. Not saved here, so the
    // layout is worked out the same way on every start.
    onCoveredRowsChanged: if (height > 0 && dragKey === "") pages = normalise(pages, -1)
    function firstCell(page) { return page === 0 ? coveredRows * cols : 0 }
    // The first empty cell of a page an app may go in, or -1.
    function freeCell(cells, page) {
        for (let i = firstCell(page); i < capacity(page); i++) {
            if ((cells[i] || "") === "") return i
        }
        return -1
    }
    function cellX(index) { return gridSide + (index % cols) * cellW }
    function cellY(page, index) { return gridTop(page) + Math.floor(index / cols) * cellH(page) - rowGap / 2 }

    // The arrangement on screen: pages of grid cells in reading order, each
    // a desktop id or "" for an empty cell. An app keeps the cell it was put
    // in, gaps and all, as on Android: nothing packs towards the top. The
    // dock is a row of its own, the same on every page.
    property var pages: [[]]
    property var dock: ["", "", "", ""]
    function fitDock(cells) {
        const out = cells.slice(0, cols)
        while (out.length < cols) out.push("")
        return out
    }
    readonly property int pageCount: pages.length
    property int currentPage: 0

    // The saved pages, or the default set laid out from the bottom row of
    // the grid up, as the Home board has them over the dock.
    function savedPages() {
        Apps.count
        const saved = Defaults.pages(HomeLayout, Apps)
        if (HomeLayout.saved) return saved
        return saved.map(apps => {
            const page = []
            const rowsUsed = Math.min(gridRows, Math.ceil(apps.length / cols))
            const first = (gridRows - rowsUsed) * cols
            apps.slice(0, gridRows * cols).forEach((id, i) => put(page, first + i, id))
            return page
        })
    }

    function hasApps(page) { return page.some(id => id !== "") }
    function put(page, index, id) {
        while (page.length < index) page.push("")
        page[index] = id
    }
    // Keeps every app in its cell. Only an app past the last cell a page
    // has room for now (a widget came, the size went large) moves on, to
    // the first free cell of the next page. Drops pages left without apps
    // (all but the first, and any the drag has just made).
    function normalise(input, keepEmptyAt) {
        const out = []
        let carry = []
        for (let i = 0; i < input.length || carry.length > 0; i++) {
            const page = (i < input.length ? input[i] : []).slice()
            const cap = capacity(i)
            const over = page.slice(cap).filter(id => id !== "")
            page.length = Math.min(page.length, cap)
            // Under the widgets: onto this page's first free cells, then on.
            const covered = []
            for (let c = 0; c < Math.min(firstCell(i), page.length); c++) {
                if (page[c] !== "") covered.push(page[c])
                page[c] = ""
            }
            for (const id of covered.concat(carry)) {
                const free = freeCell(page, i)
                if (free < 0) over.push(id)
                else put(page, free, id)
            }
            carry = over
            while (page.length > 0 && page[page.length - 1] === "") page.pop()
            out.push(page)
        }
        return out.filter((p, n) => n === 0 || hasApps(p) || n === keepEmptyAt)
    }

    property bool saving: false
    function refresh() {
        if (saving || editing || dragKey !== "" || height <= 0) return
        Apps.count
        const d = fitDock(Defaults.dock(HomeLayout, Apps).map(id => id !== "" && Apps.installed(id) ? id : ""))
        const installed = savedPages().map(p => p.map(id => id !== "" && Apps.installed(id) && d.indexOf(id) < 0 ? id : ""))
        dock = d
        pages = normalise(installed, -1)
        if (currentPage >= pages.length) pager.showPage(pages.length - 1)
    }
    Connections {
        target: HomeLayout
        function onChanged() { home.refresh() }
    }
    // Apps installed or removed since the shell last looked: new ones go on
    // home, in the first free place on the last page (home/addNewApps), with
    // a "new" dot until first opened; removed ones come off it.
    function appsChanged() {
        const change = HomeLayout.appsChanged(Apps.ids())
        // A removed app's place in the dock goes to the Wild OS app that
        // replaces it (homedefaults SUCCESSORS), moved there from its page.
        const placed = []
        const inDock = id => placed.indexOf(id) >= 0 || HomeLayout.dock.indexOf(id) >= 0
        const keep = id => {
            if (placed.indexOf(id) >= 0) return ""
            if (change.removed.indexOf(id) < 0) return id
            const next = Defaults.successor(id, Apps, inDock)
            if (next !== "") placed.push(next)
            return next
        }
        if (change.removed.length > 0 && HomeLayout.dockSaved) {
            HomeLayout.dock = HomeLayout.dock.map(keep)
        }
        if ((change.removed.length > 0 || placed.length > 0) && HomeLayout.saved) {
            HomeLayout.pages = HomeLayout.pages.map(p => p.map(id => placed.indexOf(id) >= 0
                                                                     || change.removed.indexOf(id) >= 0 ? "" : id))
        }
        if (change.added.length === 0) return
        HomeLayout.markNew(change.added)
        if (!Style.homeAddNewApps) return
        for (const id of change.added) addApp(id)
    }
    Connections {
        target: Apps
        function onCountChanged() {
            home.appsChanged()
            if (home.editing) {
                home.pages = home.pages.map(p => p.map(id => id !== "" && Apps.installed(id) ? id : ""))
            } else {
                home.refresh()
            }
        }
    }
    onWidgetsBottomChanged: refresh()
    onDenseChanged: refresh()
    onHeightChanged: refresh()
    Component.onCompleted: {
        refresh()
        appsChanged()
    }

    // One ListModel entry per app on home; buttons are positioned from
    // pages, so a reorder moves buttons rather than rebuilding them (a
    // rebuilt button would drop the finger mid-drag).
    ListModel { id: onHome }
    onPagesChanged: {
        const wanted = {}
        for (const p of pages) for (const id of p) if (id !== "") wanted[id] = true
        // The dragged app's button holds the finger: it stays until the
        // drop, even while the app sits in the dock.
        if (dragKey !== "") wanted[dragKey] = true
        for (let i = onHome.count - 1; i >= 0; i--) {
            if (!wanted[onHome.get(i).appKey]) onHome.remove(i)
        }
        const have = {}
        for (let i = 0; i < onHome.count; i++) have[onHome.get(i).appKey] = true
        for (const id in wanted) if (!have[id]) onHome.append({ appKey: id })
    }
    function slotOf(id) {
        const d = dock.indexOf(id)
        if (d >= 0) return { area: "dock", page: -1, index: d }
        for (let p = 0; p < pages.length; p++) {
            const i = pages[p].indexOf(id)
            if (i >= 0) return { area: "page", page: p, index: i }
        }
        return { area: "page", page: 0, index: 0 }
    }
    function isOnHome(id) {
        return id !== "" && (dock.indexOf(id) >= 0 || pages.some(p => p.indexOf(id) >= 0))
    }
    // Saved as arranged on screen. How many fit on a page changes with the
    // widgets, so the split is redone for display, never baked in.
    // The dock and the pages are written one after the other; home reloading
    // between the two read a half-written layout and lost apps.
    function save() {
        saving = true
        HomeLayout.dock = dock
        HomeLayout.pages = pages.filter((p, n) => n === 0 || hasApps(p))
        saving = false
    }

    function startEditing() {
        if (editing) return
        menu.close()
        editing = true
    }
    function finishEditing() {
        if (!editing) return
        widgetSheet.shown = false
        editing = false
        save()
        refresh()
    }
    // Taken off home, an app leaves its cell empty; the rest stay put.
    function removeApp(id) {
        pages = pages.map(p => p.map(x => x === id ? "" : x))
        dock = dock.map(x => x === id ? "" : x)
        if (!editing) save()
    }
    // A new app: the first free cell of the last page, or a new page.
    function addApp(id) {
        if (isOnHome(id)) return
        const next = pages.map(p => p.slice())
        let page = next.length - 1
        let free = freeCell(next[page], page)
        if (free < 0) {
            next.push([])
            page++
            free = 0
        }
        put(next[page], free, id)
        pages = normalise(next, -1)
        save()
    }

    // Centre of an app's icon on screen, for opening from and closing to it.
    function iconCentre(appIdOrKey) {
        for (let i = 0; i < buttons.count; i++) {
            const item = buttons.itemAt(i)
            if (item && (item.appKey === appIdOrKey || Apps.appIdFor(item.appKey) === appIdOrKey)) {
                return item.mapToItem(home, item.width / 2, Theme.u(6) + item.iconSize / 2)
            }
        }
        return Qt.point(width / 2, height - Theme.u(120))
    }

    // Recedes while an app or a panel is in front (Proto: scale 0.9 and
    // brightness 0.45 behind an app, 0.92 / 0.35 behind recents, 0.97 / 0.55
    // behind the shade and controls).
    readonly property string depth: {
        if (!shell) return "idle"
        if (shell.panel === "launch") return "app"
        if (shell.panel === "recents") return "recents"
        if (shell.panel === "shade" || shell.panel === "controls") return "panel"
        return "idle"
    }
    onDepthChanged: if (depth !== "idle") menu.close()

    // How far a swipe home has pulled the app away (0 to 1): home grows from
    // behind the app (scale 0.9, brightness 0.45) to its own size with it.
    property real reveal: 0
    readonly property bool revealing: !!shell && (shell.liveState === "swipe" || shell.liveState === "settle")
    Behavior on reveal {
        enabled: !!home.shell && home.shell.liveState === "settle"
        NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
    }
    Connections {
        target: home.shell
        function onLiveStateChanged() {
            // Springing back animates it (the Behavior above); otherwise at once.
            if (home.shell.liveState !== "swipe") home.reveal = 0
        }
    }

    // L5: unlocking, home comes up from slightly smaller to meet the lock
    // screen as it grows away.
    Spring {
        id: arrive
        token: Motion.spatialSlow
        precision: 0.001
        to: 1
    }
    // Called as the lock screen starts to fade (LockScreen.leaving), so
    // home comes up underneath it rather than snapping down in plain view.
    function arriveFromLock() {
        if (Motion.reduced) return
        arrive.jump(0.92)
        arrive.release(1)
    }

    Item {
        id: content
        anchors.fill: parent
        transformOrigin: Item.Center
        transform: Scale {
            origin.x: content.width / 2
            origin.y: content.height / 2
            xScale: arrive.value
            yScale: arrive.value
        }
        scale: home.revealing ? 0.9 + 0.1 * home.reveal
             : home.depth === "app" ? 0.9 : home.depth === "recents" ? 0.92 : home.depth === "panel" ? 0.97 : 1
        Behavior on scale {
            enabled: (!home.revealing) && !Motion.reduced
            SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.001 }
        }

        Wallpaper {
            anchors.fill: parent
            dimTop: 0.24
            dimBottom: 0.35
            // Only the icons come up to meet the unlock; the wallpaper stays
            // put, or a black rim would show around it.
            transform: Scale {
                origin.x: content.width / 2
                origin.y: content.height / 2
                xScale: 1 / arrive.value
                yScale: 1 / arrive.value
            }
        }

        // Edit mode darkens the wallpaper (EditHome board: rgba(10,11,13,0.45)).
        Rectangle {
            anchors.fill: parent
            color: "#0a0b0d"
            opacity: home.editing ? 0.45 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        }

        StatusBar {
            id: status
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
        }

        Flickable {
            id: pager
            anchors.fill: parent
            contentWidth: width * home.pageCount
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            interactive: home.pageCount > 1 && home.dragKey === ""
            pressDelay: 0
            // Picked up, an app's page shrinks to a card with the pages
            // either side showing, as on Android; the dock stays as it is.
            transform: Scale {
                origin.x: pager.width / 2
                origin.y: Theme.u((56 + home.gridBottom) / 2)
                xScale: cardScale.value
                yScale: cardScale.value
            }
            Spring {
                id: cardScale
                token: Motion.panel
                precision: 0.001
                to: home.dragKey !== "" ? 0.8 : 1
            }

            function showPage(n) {
                home.currentPage = Math.max(0, Math.min(home.pageCount - 1, n))
                snap.to = home.currentPage * width
                snap.restart()
            }
            onMovementEnded: {
                showPage(Math.round(contentX / width))
            }
            onWidthChanged: contentX = home.currentPage * width
            NumberAnimation {
                id: snap
                target: pager
                property: "contentX"
                duration: Theme.ms(360)
                easing.type: Easing.Bezier
                easing.bezierCurve: Theme.curve
            }

            // Empty space: swipe up for All apps, pull down for the
            // pull-down (as from the top edge, under the finger), hold to
            // arrange home, tap to finish arranging, double-tap to turn the
            // screen off. A MouseArea, so the press is not also delivered to
            // what lies beneath.
            Item {
                width: pager.contentWidth
                height: pager.height
                MouseArea {
                    id: space
                    anchors.fill: parent
                    pressAndHoldInterval: Theme.holdMs + 70
                    property real startY: 0
                    // A finger that has moved is swiping, however long it
                    // has been down: only a still one starts arranging.
                    property bool moved: false
                    property bool pulling: false
                    property bool raising: false
                    onPressed: (mouse) => {
                        startY = mouse.y
                        moved = false
                        pulling = false
                        raising = false
                        sleepOnRelease = false
                    }
                    onPositionChanged: (mouse) => {
                        if (Math.abs(startY - mouse.y) > Theme.u(10)) moved = true
                        const dy = mouse.y - startY
                        if (!pulling && !raising && !home.editing && dy > Theme.u(16)) {
                            pulling = true
                            preventStealing = true
                            home.pullBegin()
                        } else if (!pulling && !raising && !home.editing && dy < -Theme.u(16)) {
                            raising = true
                            preventStealing = true
                            home.appsBegin()
                        }
                        if (pulling) home.pullMove(dy - Theme.u(16))
                        if (raising) home.appsMove(-dy - Theme.u(16))
                    }
                    function finish() {
                        if (pulling) home.pullEnd()
                        if (raising) home.appsEnd()
                        pulling = false
                        raising = false
                        preventStealing = false
                    }
                    onReleased: (mouse) => {
                        if (sleepOnRelease) {
                            sleepOnRelease = false
                            Power.turnScreenOff()
                        }
                        finish()
                    }
                    onCanceled: {
                        sleepOnRelease = false
                        finish()
                    }
                    onClicked: (mouse) => {
                        if (home.editing && Math.abs(startY - mouse.y) < Theme.u(10)) home.finishEditing()
                    }
                    // Off once the finger lifts: the lock screen mapping over a
                    // finger still down would leave this press held, and the
                    // hold would start arranging home behind the lock.
                    property bool sleepOnRelease: false
                    onDoubleClicked: if (!home.editing && !moved) sleepOnRelease = true
                    onPressAndHold: if (!moved && !sleepOnRelease && !home.shell.locked) home.startEditing()
                }
            }

            // The pages as cards while an app is dragged.
            Repeater {
                model: home.dragKey !== "" ? home.pageCount + 1 : 0
                Rectangle {
                    required property int index
                    x: index * home.width + Theme.u(6)
                    y: Theme.u(48)
                    width: home.width - Theme.u(12)
                    height: Theme.u(home.gridBottom - 40)
                    radius: Theme.u(28)
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.22)
                }
            }
            // Where the dragged app will land, in a page.
            Rectangle {
                readonly property var t: home.dragTarget
                visible: home.dragKey !== "" && t !== null && t.area === "page"
                x: t && t.area === "page" ? t.page * home.width + Theme.u(home.cellX(t.index) + (home.cellW - home.iconDesign) / 2) : 0
                y: t && t.area === "page" ? Theme.u(home.cellY(t.page, t.index) + (home.cellH(t.page) - home.buttonH) / 2 + 6) : 0
                width: Theme.u(home.iconDesign)
                height: width
                radius: width * 0.3
                color: "transparent"
                border.width: Theme.u(2)
                border.color: Qt.rgba(1, 1, 1, 0.45)
            }

            // Page one: the at-a-glance line (Home board): the date, a hair
            // divider and the weather when there is one; it opens Calendar.
            Row {
                id: header
                x: Theme.u(24)
                y: Theme.u(home.headerTop)
                spacing: Theme.u(10)
                opacity: home.editing ? 0 : 1
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Clock.date
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(20)
                    font.weight: Theme.weight(Font.Medium)
                    font.letterSpacing: -0.01 * Theme.u(20)
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.35)
                }
                Rectangle {
                    visible: home.weather !== null
                    anchors.verticalCenter: parent.verticalCenter
                    width: 1
                    height: Theme.u(16)
                    color: Qt.rgba(1, 1, 1, 0.4)
                }
                Text {
                    visible: home.weather !== null
                    anchors.verticalCenter: parent.verticalCenter
                    text: home.weather ? home.weather.temp : ""
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.weight: Theme.weight(Font.Normal)
                    font.pixelSize: Theme.u(20)
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.35)
                }
                TapHandler {
                    enabled: !home.editing
                    onTapped: home.openFirst(["org.wildos.Calendar", "org.gnome.Calendar"])
                }
            }

            WidgetFrame {
                id: weatherFrame
                visible: home.showWeather
                editing: home.editing
                wiggleIndex: 0
                x: Theme.u(16)
                y: Theme.u(home.widgetsTop)
                width: home.showFavourites ? (home.width - Theme.u(32 + 12)) / 2 : home.width - Theme.u(32)
                height: Theme.u(132)
                onRemove: home.removeWidget("weather")
                WeatherCard { anchors.fill: parent; weather: home.weather }
            }
            WidgetFrame {
                visible: home.showFavourites
                editing: home.editing
                wiggleIndex: 1
                x: home.showWeather ? weatherFrame.x + weatherFrame.width + Theme.u(12) : Theme.u(16)
                y: Theme.u(home.widgetsTop)
                width: home.showWeather ? weatherFrame.width : (home.width - Theme.u(32 + 12)) / 2
                height: Theme.u(132)
                onRemove: home.removeWidget("favourites")
                FavouritesCard {
                    anchors.fill: parent
                    people: home.favourites
                    TapHandler {
                        enabled: !home.editing
                        onTapped: home.openFirst(["org.wildos.Contacts", "org.gnome.Contacts"])
                    }
                }
            }
            WidgetFrame {
                visible: home.showMedia
                editing: home.editing
                wiggleIndex: 0
                x: Theme.u(16)
                y: Theme.u(home.mediaTop)
                width: home.width - Theme.u(32)
                height: Theme.u(76)
                onRemove: home.removeWidget("media")
                MediaCard {
                    anchors.fill: parent
                    readonly property bool live: Media.available
                    // Resume after restart: the last track, ready to play again.
                    readonly property bool resume: !live && preview.media === null && Media.resumable
                    idle: !live && preview.media === null
                    title: live ? Media.title : preview.media ? preview.media.title
                         : resume ? Media.lastTitle : "Nothing playing"
                    detail: live ? (Media.artist !== "" ? Media.artist : Media.player)
                                 : preview.media ? preview.media.where
                                 : resume ? (Media.lastArtist !== "" ? Media.lastArtist : qsTr("Tap play to carry on"))
                                 : "Tap to open Music"
                    progress: live ? Media.progress : preview.media ? preview.media.progress : 0
                    playing: live ? Media.playing : preview.media ? preview.media.playing : false
                    artUrl: live ? Media.artUrl : ""
                    enabled: !home.editing
                    onOpen: home.openFirst(live && Media.desktopEntry !== "" ? [Media.desktopEntry]
                                           : resume ? [Media.lastEntry] : ["org.wildos.Encore"])
                    onToggle: {
                        if (live) {
                            Media.playPause()
                        } else if (resume) {
                            Media.resume()
                            home.openFirst([Media.lastEntry])
                        } else {
                            home.openFirst(["org.wildos.Encore"])
                        }
                    }
                    onPrevious: if (live) Media.previous()
                    onNext: if (live) Media.next()
                }
            }

            Repeater {
                id: buttons
                model: onHome
                delegate: AppButton {
                    id: button
                    required appKey
                    readonly property var slot: home.slotOf(appKey)
                    width: Theme.u(home.cellW)
                    x: slot.page * home.width + Theme.u(home.cellX(slot.index))
                    y: Theme.u(home.cellY(slot.page, slot.index) + (home.cellH(slot.page) - home.buttonH) / 2)
                    editing: home.editing
                    wiggleIndex: slot.index
                    ghost: home.dragKey === appKey
                    Behavior on x { enabled: (home.editing || home.dragKey !== "") && !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
                    Behavior on y { enabled: (home.editing || home.dragKey !== "") && !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
                    onLaunch: (key, origin) => home.shell.openApp(key, origin)
                    onRaiseBegin: home.appsBegin()
                    onRaiseMove: (dy) => home.appsMove(dy)
                    onRaiseEnd: home.appsEnd()
                    canPull: true
                    onPullBegin: home.pullBegin()
                    onPullMove: (dy) => home.pullMove(dy)
                    onPullEnd: home.pullEnd()
                    onHeld: (b) => menu.openFor(b, true)
                    onRemove: (key) => home.removeApp(key)
                    onDragStarted: (b, p) => home.beginDrag(b, p)
                    onDragMoved: (p) => home.moveDrag(p)
                    onDragEnded: (p) => home.endDrag(p)
                }
            }
        }

        // The dock: the same row on every page, Android's hotseat. Icons
        // only, as there.
        // Four buttons that stay, each showing whatever its cell holds: a
        // button rebuilt under a dragging finger would lose the drop.
        Repeater {
            model: home.cols
            delegate: AppButton {
                required property int index
                readonly property string cellKey: home.dock[index] || ""
                appKey: cellKey
                opacity: cellKey === "" || ghost ? 0 : 1
                showLabel: false
                width: Theme.u(home.cellW)
                x: Theme.u(home.cellX(index))
                y: Theme.u(home.dockTop)
                editing: home.editing
                wiggleIndex: index
                ghost: home.dragKey !== "" && home.dragKey === appKey
                onLaunch: (key, origin) => { if (key !== "") home.shell.openApp(key, origin) }
                onRaiseBegin: home.appsBegin()
                onRaiseMove: (dy) => home.appsMove(dy)
                onRaiseEnd: home.appsEnd()
                onHeld: (b) => { if (b.appKey !== "") menu.openFor(b, true) }
                onRemove: (key) => home.removeApp(key)
                onDragStarted: (b, p) => home.beginDrag(b, p)
                onDragMoved: (p) => home.moveDrag(p)
                onDragEnded: (p) => home.endDrag(p)
            }
        }
        // Where the dragged app will land, in the dock.
        Rectangle {
            readonly property var t: home.dragTarget
            visible: home.dragKey !== "" && t !== null && t.area === "dock"
            x: t && t.area === "dock" ? Theme.u(home.cellX(t.index) + (home.cellW - home.iconDesign) / 2) : 0
            y: Theme.u(home.dockTop + 6)
            width: Theme.u(home.iconDesign)
            height: width
            radius: width * 0.3
            color: "transparent"
            border.width: Theme.u(2)
            border.color: Qt.rgba(1, 1, 1, 0.45)
        }

        // Dropped here, a dragged app comes off home (Android's Remove).
        Item {
            id: removeZone
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(10)
            width: removeRow.width + Theme.u(32)
            height: Theme.u(44)
            opacity: home.dragKey !== "" ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Rectangle {
                anchors.fill: parent
                radius: Theme.cornerFor(height)
                color: home.dragTarget && home.dragTarget.area === "remove" ? Qt.rgba(0.9, 0.28, 0.3, 0.9) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.ms(150) } }
            }
            Row {
                id: removeRow
                anchors.centerIn: parent
                spacing: Theme.u(8)
                Glyph {
                    color: Theme.wallText
                    anchors.verticalCenter: parent.verticalCenter
                    size: Theme.u(18)
                    path: "M6 6l12 12M18 6l-12 12"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Remove")
                    color: Theme.wallText
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                    font.weight: Theme.weight(Font.DemiBold)
                }
            }
        }

        TimerPill {
            visible: home.showTimer && !home.editing
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(home.dotsY - 30)
            name: home.timer ? home.timer.name : ""
            remaining: home.timer ? home.timer.left : ""
            progress: home.timer ? home.timer.progress : 0
        }

        // Page dots (EditHome board): the current page is an 18pt pill.
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(home.dotsY - 3)
            spacing: Theme.u(7)
            visible: home.pageCount > 1 || home.editing || home.dragKey !== ""
            Repeater {
                model: home.pageCount
                Rectangle {
                    required property int index
                    width: Theme.u(index === home.currentPage ? 18 : 6)
                    height: Theme.u(6)
                    radius: Theme.u(3)
                    color: index === home.currentPage ? Theme.wallText : Qt.rgba(1, 1, 1, 0.4)
                    Behavior on width { enabled: !Motion.reduced; SpringAnimation { spring: Motion.qtSoft.spring; damping: Motion.qtSoft.damping; epsilon: 0.25 } }
                    MouseArea { anchors.fill: parent; anchors.margins: -Theme.u(10); onClicked: pager.showPage(index) }
                }
            }
        }
        Text {
            visible: home.editing && home.dragKey === ""
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.u(home.dockTop + home.dockH + 4)
            text: "Drag to move · drag to the edge for a new page"
            color: Theme.wallTextSecondary
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(13)
        }

        // Edit mode controls (EditHome board).
        Item {
            id: editBar
            x: Theme.u(16)
            y: Theme.u(56)
            width: parent.width - Theme.u(32)
            height: Theme.u(40)
            opacity: home.editing ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }

            EditPill {
                id: addWidget
                anchors.left: parent.left
                text: "Add widget"
                glyph: "M12 5v14M5 12h14"
                glyphStroke: 2.2
                onClicked: widgetSheet.shown = true
            }
            // Evenly between its neighbours, as the three sit on the board.
            EditPill {
                x: (addWidget.width + done.x) / 2 - width / 2
                text: "Customise"
                glyph: "M13.5 5a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3zM17.5 9a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3zM8.5 6a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3zM6.5 11a1.5 1.5 0 1 1 0 3a1.5 1.5 0 1 1 0 -3zM12 2a10 10 0 0 0 0 20c1.1 0 2-.9 2-2 0-.5-.2-1-.5-1.3-.3-.4-.5-.8-.5-1.3 0-1.1.9-2 2-2h2.4A5.6 5.6 0 0 0 22 9.8C22 5.5 17.5 2 12 2z"
                onClicked: Apps.openSettingsPage("style-home")
            }
            Rectangle {
                id: done
                anchors.right: parent.right
                width: doneText.implicitWidth + Theme.u(40)
                height: parent.height
                radius: Theme.radiusTile
                color: Theme.accent
                Text {
                    id: doneText
                    anchors.centerIn: parent
                    text: "Done"
                    color: Theme.accentInk
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.u(15)
                    font.weight: Theme.weight(Font.Bold)
                }
                MouseArea { anchors.fill: parent; onClicked: home.finishEditing() }
            }
        }

        // The icon under the finger while it is dragged, a little larger,
        // upright, as Android lifts it.
        Item {
            id: lifted
            visible: home.dragKey !== ""
            width: Theme.u(home.cellW)
            height: liftedIcon.height + (liftedLabel.visible ? Theme.u(8) + liftedLabel.height : 0)
            x: home.dragPos.x - width / 2
            y: home.dragPos.y - liftedIcon.height / 2
            scale: 1.1
            z: 10
            AppIcon {
                id: liftedIcon
                // The shadow is drawn through a layer, which does not draw
                // for an item that starts out hidden, as this one does.
                shadow: false
                anchors.horizontalCenter: parent.horizontalCenter
                size: Theme.u(home.iconDesign)
                source: home.dragKey !== "" ? Apps.icon(home.dragKey) : ""
            }
            Text {
                id: liftedLabel
                visible: true
                anchors.top: liftedIcon.bottom
                anchors.topMargin: Theme.u(8)
                anchors.horizontalCenter: parent.horizontalCenter
                text: home.dragKey !== "" ? Apps.name(home.dragKey) : ""
                color: Theme.wallText
                font.family: Theme.fontUi
                font.pixelSize: Theme.u(14)
                font.weight: Theme.weight(Font.DemiBold)
            }
        }
    }

    // Dims behind an opening app or a panel.
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: home.revealing ? 0.55 * (1 - home.reveal)
               : home.depth === "app" ? 0.55 : home.depth === "recents" ? 0.65 : home.depth === "panel" ? 0.45 : 0
        Behavior on opacity {
            enabled: !home.revealing
            NumberAnimation { duration: Theme.moveMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve }
        }
    }

    LongPressMenu {
        id: menu
        anchors.fill: parent
        onEditHome: home.startEditing()
        onLaunchApp: (key) => home.shell.openApp(key, home.iconCentre(key))
        onRemoveFromHome: (key) => home.removeApp(key)
        onAppInfoOpened: {
            const settings = ["org.wildos.Settings", "org.gnome.Settings"].find(id => Apps.installed(id))
            if (settings) home.shell.expectApp(Apps.appIdFor(settings))
        }
    }

    AddWidgetSheet {
        id: widgetSheet
        anchors.fill: parent
        hasWeather: home.weather !== null
        hasTimer: home.timer !== null
    }

    function openAllApps() {
        if (shell && !editing && !menu.shown) shell.panel = "apps"
    }

    // Pull down anywhere on home: the pull-down comes under the finger as
    // from the top edge (TopEdge.qml) and settles by distance and speed.
    property var pullSamples: []
    property real pullDy: 0
    function pullBegin() {
        if (!shell || menu.shown) return
        pullSamples = []
        pullDy = 0
        shell.panelDrag = 0.001
        shell.panelPulling = "shade"
    }
    function pullMove(dy) {
        if (!shell || shell.panelPulling !== "shade") return
        pullDy = dy
        const now = Date.now()
        pullSamples = pullSamples.filter(p => now - p.t < 150).concat([{ t: now, y: dy }])
        shell.panelDrag = Math.max(0.001, Math.min(1, dy / Math.max(1, height)))
    }
    function pullEnd() {
        if (!shell || shell.panelPulling !== "shade") return
        const now = Date.now()
        const recent = pullSamples.filter(p => now - p.t < 100)
        let v = 0
        if (recent.length > 1) {
            const a = recent[0], b = recent[recent.length - 1]
            if (b.t > a.t) v = (b.y - a.y) * 1000 / Math.max(40, b.t - a.t)
        }
        if ((pullDy > Theme.u(56) || v > Theme.u(350)) && v > -Theme.u(300)) shell.panel = "shade"
        shell.panelDrag = 0
        shell.panelPulling = ""
    }

    // Swipe up anywhere on home: All apps comes up under the finger, 1:1,
    // and on release opens or drops back by distance and speed, as Android's
    // drawer. It used to open only once the finger was off, on a fixed
    // animation that ignored the swipe.
    property var appsSamples: []
    property real appsDy: 0
    function appsBegin() {
        if (!shell || editing || menu.shown) return
        appsSamples = []
        appsDy = 0
        shell.panelDrag = 0.001
        shell.panelPulling = "apps"
    }
    // dy: how far up the finger has gone.
    function appsMove(dy) {
        if (!shell || shell.panelPulling !== "apps") return
        appsDy = dy
        const now = Date.now()
        appsSamples = appsSamples.filter(p => now - p.t < 100).concat([{ t: now, y: dy }])
        shell.panelDrag = Math.max(0.001, Math.min(1, dy / Math.max(1, height)))
    }
    function appsEnd() {
        if (!shell || shell.panelPulling !== "apps") return
        // Measured up to now: a finger that stopped before letting go is not
        // a fling, however fast it was going before.
        const now = Date.now()
        const recent = appsSamples.filter(p => now - p.t < 100)
        let v = 0
        if (recent.length > 1) v = (recent[recent.length - 1].y - recent[0].y) * 1000 / Math.max(40, now - recent[0].t)
        if ((appsDy > Theme.u(80) || v > Theme.u(350)) && v > -Theme.u(300)) shell.panel = "apps"
        // In this order: All apps stops following before the pull reads 0,
        // or it would drop to the bottom for a frame on the way.
        shell.panelPulling = ""
        shell.panelDrag = 0
    }

    // Media polls the player's position only while a music card with a
    // progress line is on screen: this one, or the full quick controls'.
    Binding {
        target: Media
        property: "showingProgress"
        value: Power.screenOn && !!home.shell && !home.shell.locked
               && ((home.shell.homeShown && home.showMedia && home.currentPage === 0 && home.depth === "idle")
                   || home.shell.panel === "controls")
    }

    function removeWidget(id) {
        HomeLayout.widgets = HomeLayout.widgets.filter(w => w !== id)
    }

    function openFirst(ids) {
        const id = ids.find(x => Apps.installed(x))
        if (id) shell.openApp(id, Qt.point(width / 2, height / 2))
    }

    // Dragging an app, as Android does (docs/gestures.md). The app goes to
    // the cell nearest the finger, in a page or the dock, outlined while it
    // is held there; an app already in that cell moves to the nearest free
    // cell beside it. Each move is worked out from the arrangement when the
    // drag began, so apps the finger only passes over stay put. Holding it
    // at a side edge turns the page, past the last page onto a new one; the
    // top of the screen is Remove.
    property string dragKey: ""
    property point dragPos: Qt.point(0, 0)
    property var dragBase: ({ pages: [], dock: [] })
    property var dragTarget: null

    function beginDrag(button, scenePos) {
        if (button.appKey === "") return
        menu.close()
        dragKey = button.appKey
        dragBase = { pages: pages.map(p => p.slice()), dock: dock.slice() }
        dragTarget = null
        dragPos = content.mapFromItem(null, scenePos.x, scenePos.y)
    }

    function targetAt(pos) {
        const dx = pos.x / Theme.scale, dy = pos.y / Theme.scale
        if (dy < 64) return { area: "remove" }
        const col = Math.max(0, Math.min(cols - 1, Math.floor((dx - gridSide) / cellW)))
        if (dy > dockTop - 10) return { area: "dock", page: -1, index: col }
        // The pages are shrunk while dragging: read the finger in the page.
        const p = pager.contentItem.mapFromItem(content, pos.x, pos.y)
        const page = currentPage
        const px = (p.x - page * width) / Theme.scale, py = p.y / Theme.scale
        const c = Math.max(0, Math.min(cols - 1, Math.floor((px - gridSide) / cellW)))
        const r = Math.max(firstCell(page) / cols, Math.min(rows(page) - 1, Math.floor((py - gridTop(page)) / cellH(page))))
        return { area: "page", page: page, index: r * cols + c }
    }

    function moveDrag(scenePos) {
        if (dragKey === "") return
        dragPos = content.mapFromItem(null, scenePos.x, scenePos.y)
        const edge = Theme.u(24)
        const inDock = dragPos.y / Theme.scale > dockTop - 10
        if (!inDock && (dragPos.x < edge || dragPos.x > width - edge)) {
            if (!edgeTimer.running) {
                edgeTimer.direction = dragPos.x < edge ? -1 : 1
                edgeTimer.start()
            }
            return
        }
        edgeTimer.stop()
        place(targetAt(dragPos))
    }

    // The nearest free cell to `index` in `cells` (a page of `page`, or the
    // dock), or -1.
    function nearestFree(cells, index, area, page) {
        const size = area === "dock" ? cells.length : capacity(page)
        let best = -1, bestD = 1e9
        for (let i = area === "dock" ? 0 : firstCell(page); i < size; i++) {
            if (i === index || (cells[i] || "") !== "") continue
            const d = area === "dock" ? Math.abs(i - index)
                : Math.hypot(i % cols - index % cols, Math.floor(i / cols) - Math.floor(index / cols))
            if (d < bestD) { bestD = d; best = i }
        }
        return best
    }

    function place(target) {
        const same = (a, b) => a && b && a.area === b.area && a.page === b.page && a.index === b.index
        if (same(target, dragTarget)) return
        dragTarget = target
        const next = dragBase.pages.map(p => p.slice())
        const nextDock = dragBase.dock.slice()
        let origin = null
        for (let p = 0; p < next.length; p++) {
            const i = next[p].indexOf(dragKey)
            if (i >= 0) { origin = { area: "page", page: p, index: i }; next[p][i] = "" }
        }
        const d = nextDock.indexOf(dragKey)
        if (d >= 0) { origin = { area: "dock", page: -1, index: d }; nextDock[d] = "" }
        if (target.area !== "remove") {
            while (target.area === "page" && next.length <= target.page) next.push([])
            const cells = target.area === "dock" ? nextDock : next[target.page]
            const occupant = cells[target.index] || ""
            if (occupant !== "") {
                const free = nearestFree(cells, target.index, target.area, target.page)
                if (free >= 0) put(cells, free, occupant)
                else if (origin) put(origin.area === "dock" ? nextDock : next[origin.page], origin.index, occupant)
            }
            put(cells, target.index, dragKey)
        }
        pages = next
        dock = nextDock
    }
    function firstFree(page) {
        const cells = pages[page] || []
        const free = freeCell(cells, page)
        return free >= 0 ? free : cells.length
    }

    Timer {
        id: edgeTimer
        property int direction: 1
        interval: 600
        onTriggered: {
            const to = home.currentPage + direction
            if (to < 0) return
            const from = home.slotOf(home.dragKey)
            // A new page past the last, unless the app would leave its page
            // empty to sit alone on the next.
            if (to >= home.pageCount && from.area === "page"
                && home.pages[from.page].filter(id => id !== "").length <= 1) return
            pager.showPage(to)
            home.place({ area: "page", page: to, index: home.firstFree(to) })
        }
    }

    function endDrag(scenePos) {
        edgeTimer.stop()
        if (dragKey === "") return
        dragKey = ""
        dragBase = ({ pages: [], dock: [] })
        dragTarget = null
        pages = normalise(pages, -1)
        if (currentPage >= pageCount) pager.showPage(pageCount - 1)
        save()
    }
}
