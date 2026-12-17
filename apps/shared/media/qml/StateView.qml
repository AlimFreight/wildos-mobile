import QtQuick
import Wild.Ui

// What a list shows when it has nothing to show: a spinner while loading,
// or an icon, a title, a line of explanation and an optional button.
Column {
    id: state
    property bool loading: false
    property string icon
    property string iconPath
    property string title
    property string body
    property string actionText
    signal action()

    spacing: Theme.u(10)

    Spinner {
        anchors.horizontalCenter: parent.horizontalCenter
        running: state.loading
    }

    Rectangle {
        visible: !state.loading && (state.icon.length > 0 || state.iconPath.length > 0)
        anchors.horizontalCenter: parent.horizontalCenter
        width: Theme.u(64)
        height: width
        radius: width / 2
        color: Theme.surface2
        border.color: Theme.border
        border.width: 1
        Icon {
            anchors.centerIn: parent
            path: state.iconPath.length > 0 ? state.iconPath : (state.icon.length > 0 && Icons[state.icon] !== undefined ? Icons[state.icon] : "")
            size: 28
            color: Theme.textSecondary
        }
    }

    Item { width: 1; height: Theme.u(4); visible: !state.loading }

    Label {
        visible: !state.loading && text.length > 0
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: state.title
        size: 17
        weight: 600
        wrapMode: Text.WordWrap
    }
    Label {
        visible: !state.loading && text.length > 0
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: state.body
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
        lineHeight: Theme.u(21)
        lineHeightMode: Text.FixedHeight
    }
    Item { width: 1; height: Theme.u(6); visible: button.visible }
    Button {
        id: button
        visible: !state.loading && state.actionText.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        text: state.actionText
        style: "secondary"
        size: "medium"
        width: Math.max(Theme.u(140), implicitWidth)
        onClicked: state.action()
    }
}
