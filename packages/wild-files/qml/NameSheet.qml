import QtQuick
import Wild.Ui
import WildFiles.Backend

// Asks for a name: Rename and New folder. Says what is wrong with a name
// (taken, empty, a slash) as it is typed, and only lets a good one through.
Item {
    id: sheet
    property bool open: false
    property string title
    property string actionText
    property string dir
    // The item being renamed, which may keep its own name.
    property string current
    property var done: null

    readonly property string error: open ? Files.nameError(dir, field.text, current) : ""

    function ask(t, initial, action, folder, item, callback) {
        title = t
        actionText = action
        dir = folder
        current = item
        done = callback
        field.text = initial
        open = true
        field.input.forceActiveFocus()
        // The name without its extension, so typing replaces only that.
        const dot = initial.lastIndexOf(".")
        field.input.select(0, dot > 0 ? dot : initial.length)
        Qt.inputMethod.show()
    }

    function close() {
        open = false
        field.input.focus = false
        Qt.inputMethod.hide()
    }

    function accept() {
        if (error.length > 0) return
        const name = field.text.trim()
        const callback = done
        close()
        if (callback) callback(name)
    }

    visible: open || scrim.opacity > 0

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#000000"
        opacity: sheet.open ? 0.5 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea {
            anchors.fill: parent
            enabled: sheet.open
            onClicked: sheet.close()
        }
    }

    Sheet {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(10 + 5 + 16) + column.height + Theme.u(24) + Theme.bottomInset
        open: sheet.open
        onClosed: sheet.close()

        Column {
            id: column
            width: parent.width
            spacing: Theme.u(12)
            Label {
                width: parent.width
                text: sheet.title
                size: 20
                weight: 600
            }
            TextField {
                id: field
                width: parent.width
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                onAccepted: sheet.accept()
            }
            Label {
                width: parent.width
                // Room kept so the buttons do not jump as the line comes and goes.
                height: Theme.u(18)
                text: field.text.length > 0 || sheet.current.length > 0 ? sheet.error : ""
                size: 14
                color: Theme.textDestructive
                elide: Text.ElideRight
            }
            Row {
                width: parent.width
                spacing: Theme.u(10)
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: qsTr("Cancel")
                    style: "secondary"
                    size: "medium"
                    onClicked: sheet.close()
                }
                Button {
                    width: (parent.width - parent.spacing) / 2
                    text: sheet.actionText
                    size: "medium"
                    enabled: sheet.error.length === 0
                    onClicked: sheet.accept()
                }
            }
        }
    }
}
