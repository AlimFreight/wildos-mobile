import QtQuick

// Page header. style "title": round back button and a 24 point title
// (Privacy and security). "nav": back button and a 17 point label (App
// info). "large": a 36 point page title with no back button (Settings).
Item {
    id: header
    property string title
    property string style: "title"
    property bool showBack: style !== "large"
    property real topPadding: style === "large" ? 30 : 14
    signal back()

    implicitHeight: Theme.u(topPadding) + row.height
    height: implicitHeight

    Row {
        id: row
        y: Theme.u(header.topPadding)
        // The bare Back chevron sits 10 points into the margin, as on the
        // boards, so the arrow itself lines up with the page's edge.
        x: Theme.u(header.style === "large" ? Theme.sectionInset : Theme.pageMargin - (header.showBack ? 10 : 0))
        spacing: Theme.u(12)
        RoundButton {
            visible: header.showBack
            onClicked: header.back()
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: header.title
            size: header.style === "large" ? Theme.typeLargeTitle
                : header.style === "nav" ? Theme.typeNavTitle : Theme.typePageTitle
            weight: 600
            tracking: header.style === "large" ? -0.02 : header.style === "title" ? -0.01 : 0
            lineHeightMode: Text.FixedHeight
            lineHeight: Theme.fs(header.style === "large" ? 42 : header.style === "nav" ? 22 : 30)
            width: Math.max(0, header.width - row.x - Theme.u(header.showBack ? 46 : 0) - Theme.u(Theme.pageMargin))
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
        }
    }
}
