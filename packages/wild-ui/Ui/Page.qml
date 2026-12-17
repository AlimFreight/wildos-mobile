import QtQuick

// A scrolling page with a header. Items placed inside stack vertically in a
// full-width column; give them horizontal anchors and margins (16 for cards,
// 22 for section headings). Pushed and popped by the AppWindow's stack.
//
// headerStyle: "title" (back + 24 point title), "nav" (back + 17 point),
// "large" (36 point page title), "none".
Item {
    id: page
    property string title
    property string headerStyle: "title"
    property bool showBack: headerStyle !== "large" && headerStyle !== "none"
    property real headerTopPadding: headerStyle === "large" ? 30 : headerStyle === "nav" ? 54 : 14
    property real bottomPadding: 24
    property color background: Theme.bgPage
    property Item pageStack
    property alias flickable: flick
    property alias header: pageHeader
    // Anything drawn behind the content and header, such as a wallpaper
    // band; it scrolls with the page.
    property alias backdrop: backdropHolder.data
    default property alias content: column.data
    // Items drawn over the whole page and not scrolled, such as a Sheet.
    property alias overlay: overlayHolder.data
    // Pull to refresh: set refreshable, bind refreshing to the work and
    // start it in onRefresh.
    property bool refreshable: false
    property bool refreshing: false
    signal refresh()
    signal back()

    onBack: {
        if (pageStack && pageStack.depth > 1) {
            pageStack.pop()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: page.background
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, inner.height)
        flickableDirection: Flickable.VerticalFlick
        pressDelay: 60

        Item {
            id: inner
            width: flick.width
            height: Theme.topInset + pageHeader.height + column.height + Theme.u(page.bottomPadding) + Theme.bottomInset

            Item {
                id: backdropHolder
                width: parent.width
                height: parent.height
            }

            PageHeader {
                id: pageHeader
                y: Theme.topInset
                width: parent.width
                visible: page.headerStyle !== "none"
                height: visible ? implicitHeight : 0
                title: page.title
                style: page.headerStyle === "none" ? "title" : page.headerStyle
                showBack: page.showBack
                topPadding: page.headerTopPadding
                onBack: page.back()
            }

            Column {
                id: column
                y: pageHeader.y + pageHeader.height
                width: parent.width
            }
        }
    }

    // The status bar floats over the page. Once content scrolls up under
    // it, the strip takes the page's colour so the clock never sits on
    // top of text, as Android does; at rest a backdrop can still show
    // through.
    Rectangle {
        width: parent.width
        height: Theme.topInset
        color: page.background
        opacity: flick.contentY > Theme.u(4) ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.ms(150) } }
    }

    Stretch { target: flick; always: page.refreshable }
    RefreshControl {
        target: flick
        active: page.refreshable
        refreshing: page.refreshing
        topOffset: Theme.topInset
        onRefresh: page.refresh()
    }

    Item {
        id: overlayHolder
        anchors.fill: parent
    }
}
