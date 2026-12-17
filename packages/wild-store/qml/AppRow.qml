import QtQuick
import Wild.Ui
import WildStore
import WildStore.Backend

// One app in a list ("Works great on Wild OS", search results, updates):
// 54 point icon, 17 point name, 14 point summary, one trust mark and the
// Get button, at least 76 high with 14 points between the parts.
Item {
    id: row
    property string appId
    readonly property var app: { Store.revision; return Store.app(appId) }
    // Overrides the summary line (the updates list shows sizes and versions).
    property string detail: ""
    signal openPage(string id)

    // The board's 76 point minimum, and room above and below when the
    // summary wraps, so the text block stays centred on the icon instead of
    // running up against the heading above.
    implicitHeight: Math.max(Theme.u(76), texts.implicitHeight + Theme.u(12))
    Accessible.role: Accessible.ListItem
    Accessible.name: (app.name || "") + ", " + (app.summary || "")

    Pressable {
        anchors.fill: parent
        anchors.rightMargin: action.width + Theme.u(8)
        feedback: false
        onClicked: row.openPage(row.app.id)
    }

    AppIconImage {
        id: icon
        anchors.verticalCenter: parent.verticalCenter
        source: row.app.icon || ""
        name: row.app.name || ""
        appId: row.app.id || ""
        size: 54
    }

    Column {
        id: texts
        anchors.left: icon.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: action.left
        anchors.rightMargin: Theme.u(14)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(3)

        Label {
            width: parent.width
            text: row.app.name || ""
            size: 17
            weight: 600
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: row.detail.length > 0 ? row.detail : (row.app.summary || "")
            size: 14
            color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.75)
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            visible: text.length > 0
        }
        // A source the person added is named on each of its apps, so they
        // are never taken for Wild OS's own.
        Label {
            width: parent.width
            visible: !!row.app.inCatalog && !row.app.verified && !!row.app.remoteTitle
            text: qsTr("From %1").arg(row.app.remoteTitle || "")
            size: 12
            weight: 600
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
        // Only a warning shows under the name; reassurance badges are gone
        // (the app's page says those things once).
        TrustLine {
            text: row.app.error || (row.app.badgeKind || "trust") !== "warning" ? "" : (row.app.badge || "")
            kind: "warning"
        }
        Label {
            width: parent.width
            visible: !!row.app.error
            text: row.app.error || ""
            size: 12
            weight: 600
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }

    GetButton {
        id: action
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        app: row.app
        onOpenPage: row.openPage(row.app.id)
    }
}
