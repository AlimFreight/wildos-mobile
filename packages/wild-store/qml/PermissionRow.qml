import QtQuick
import Wild.Ui
import WildStore

// A row of "What it can use": a 40 point #1d1f21 disc with a 20 point line
// icon, a 16 point title and a 14 point detail, at least 52 high. Things the
// app does not have are drawn at 55% so the list still shows them.
Item {
    id: row
    property var permission: ({})

    implicitHeight: Math.max(Theme.u(52), texts.implicitHeight + Theme.u(8))
    opacity: permission.used ? 1 : 0.55
    Accessible.role: Accessible.StaticText
    Accessible.name: (permission.title || "") + ". " + (permission.detail || "")

    Rectangle {
        id: disc
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.u(40)
        height: width
        radius: width / 2
        color: Theme.surface2
        Icon {
            anchors.centerIn: parent
            size: 20
            strokeWidth: 1.8
            path: {
                const own = StoreIcons.permission(row.permission.key || "")
                if (own.length > 0) return own
                const name = row.permission.icon || ""
                return Icons[name] !== undefined ? Icons[name] : ""
            }
        }
    }

    Column {
        id: texts
        anchors.left: disc.right
        anchors.leftMargin: Theme.u(14)
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.u(1)
        Label {
            width: parent.width
            text: row.permission.title || ""
            size: 16
            weight: 500
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            text: row.permission.detail || ""
            size: 14
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
        }
    }
}
