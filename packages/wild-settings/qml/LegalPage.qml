import QtQuick
import Wild.Ui
import WildSettings.Backend

// Legal information: the licence of every package on the phone, from the
// copyright files Debian packages install in /usr/share/doc.
Page {
    id: page
    title: qsTr("Legal information")

    property var packages: []
    property string open: ""
    Component.onCompleted: Sys.start("sh", ["-c", "ls /usr/share/doc | while read p; do [ -f /usr/share/doc/$p/copyright ] && echo $p; done"],
                                     r => page.packages = r.out.split("\n").filter(p => p.length > 0))

    readonly property var shown: {
        const q = search.text.trim().toLowerCase()
        return q.length === 0 ? packages : packages.filter(p => p.indexOf(q) >= 0)
    }

    Gap { size: 16 }

    Note {
        gap: 0
        text: qsTr("Wild OS Mobile is built from free software. Each part keeps its own licence, listed here as its authors wrote it.")
    }

    Gap { size: 14 }

    SearchField {
        id: search
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        placeholder: qsTr("Find a component")
    }

    Gap { size: 14 }

    Group {
        Repeater {
            model: page.shown.slice(0, 120)
            delegate: Column {
                id: entry
                required property string modelData
                width: parent.width
                property bool showDivider: false
                ListRow {
                    iconStyle: "none"
                    minHeight: 50
                    titleWeight: 400
                    title: entry.modelData
                    showDivider: entry.showDivider
                    chevron: false
                    onClicked: page.open = page.open === entry.modelData ? "" : entry.modelData
                    Icon { name: page.open === entry.modelData ? "chevronDown" : "chevron"; size: 18; opacity: 0.5 }
                }
                SelectableText {
                    visible: page.open === entry.modelData
                    width: parent.width
                    bottomPadding: Theme.u(12)
                    text: visible ? Sys.readFile("/usr/share/doc/" + entry.modelData + "/copyright") : ""
                    size: 12
                    color: Theme.textSecondary
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }
            }
        }
    }

    Note {
        text: qsTr("%1 components.").arg(page.packages.length) + (page.shown.length > 120 ? " " + qsTr("Type to find more.") : "")
    }
}
