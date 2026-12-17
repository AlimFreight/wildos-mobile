import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// Store settings (Store Settings board), opened from the Library tab. Only
// its Sources section is here: the board's update and filter switches have
// nothing behind them yet. One row per repository on this phone, Wild OS's
// own first, each opening its page, then Add source.
Page {
    id: page
    title: qsTr("Store")
    headerStyle: "nav"
    headerTopPadding: 54
    background: Theme.bgApp

    readonly property string sourceIcon: "M4 5a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 5v14c0 1.7 3.6 3 8 3s8-1.3 8-3V5M4 12c0 1.7 3.6 3 8 3s8-1.3 8-3"

    Component.onCompleted: Sources.reload()

    // The board's hairline under the header, 10 below the back button.
    Item { width: 1; height: Theme.u(10) }
    Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }

    Item {
        width: parent.width
        height: Theme.u(18) + heading.height + Theme.u(8)
        Label {
            id: heading
            x: Theme.u(16 + 6)
            y: Theme.u(18)
            text: qsTr("Sources")
            size: 13
            weight: 600
            tracking: 0.02
            color: Theme.textSecondary
            Accessible.role: Accessible.Heading
        }
    }

    Rectangle {
        x: Theme.u(16)
        width: parent.width - 2 * x
        height: rows.height
        radius: Theme.u(16)
        color: "#1a1d23"
        clip: true

        Column {
            id: rows
            width: parent.width
            Repeater {
                model: Sources.list
                delegate: SourceRow {
                    required property var modelData
                    width: rows.width
                    title: modelData.title
                    value: qsTr("On")
                    iconPath: page.sourceIcon
                    onClicked: Window.window.push(Qt.resolvedUrl("SourcePage.qml"), { name: modelData.name })
                }
            }
            SourceRow {
                width: rows.width
                title: qsTr("Add source")
                iconPath: Icons.plus
                addRow: true
                last: true
                onClicked: Window.window.push(Qt.resolvedUrl("AddSourcePage.qml"))
            }
        }
    }
}
