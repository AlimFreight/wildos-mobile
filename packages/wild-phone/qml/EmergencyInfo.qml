import QtQuick
import Wild.Ui

// The owner's emergency information, from the emergency dialer: medical
// details first (what a first responder reads), then the emergency
// contacts, each a tap from a call. Shown without an unlock only when the
// owner allowed it in Settings > Safety and emergency.
Item {
    id: infoPage
    property var info: ({})
    property bool open: false
    signal callRequested(string number)

    visible: opacity > 0
    opacity: open ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.Bezier; easing.bezierCurve: Theme.curve } }
    onOpenChanged: {
        if (open) BackHandlers.add(infoPage, () => { infoPage.open = false })
        else BackHandlers.remove(infoPage)
        // For tests/emu/emergency.py.
        console.info("emergency information " + (open ? "shown" : "hidden"))
    }

    readonly property real boardTop: Theme.topInset - Theme.u(Theme.statusBar)

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
        MouseArea { anchors.fill: parent }
    }

    Item {
        id: header
        x: Theme.u(16)
        y: infoPage.boardTop + Theme.u(54)
        width: parent.width - 2 * x
        height: Theme.u(44)
        RoundButton {
            icon: "back"
            onClicked: infoPage.open = false
        }
        Label {
            anchors.centerIn: parent
            text: qsTr("Emergency information")
            size: 17
            weight: 600
        }
    }

    Flickable {
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(20)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentHeight: column.height + Theme.u(40)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            x: Theme.u(16)
            width: parent.width - 2 * x
            spacing: Theme.u(10)

            SectionHeader {
                visible: (infoPage.info.medical || []).length > 0
                text: qsTr("Medical")
            }
            ListGroup {
                width: parent.width
                visible: (infoPage.info.medical || []).length > 0
                Repeater {
                    model: infoPage.info.medical || []
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 0
                        title: modelData.value
                        subtitle: modelData.label
                        chevron: false
                        interactive: false
                        showDivider: index > 0
                    }
                }
            }

            SectionHeader {
                visible: (infoPage.info.contacts || []).length > 0
                text: qsTr("Emergency contacts")
            }
            ListGroup {
                width: parent.width
                visible: (infoPage.info.contacts || []).length > 0
                Repeater {
                    model: infoPage.info.contacts || []
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 0
                        title: modelData.name
                        subtitle: modelData.number
                        icon: "phone"
                        chevron: false
                        showDivider: index > 0
                        onClicked: infoPage.callRequested(modelData.number)
                    }
                }
            }
        }
    }
}
