import QtQuick
import Wild.Ui

// Pick one of a few values. options: [{ value, label, detail }]. Emits
// picked(value) and goes back.
Page {
    id: page
    property var options: []
    property string current
    property string note
    signal picked(string value)

    Gap { size: 16 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.options
            delegate: ListRow {
                required property var modelData
                title: modelData.label
                subtitle: modelData.detail || ""
                titleWeight: 500
                chevron: false
                Icon {
                    visible: modelData.value === page.current
                    name: "check"
                    size: 22
                    color: Theme.accent
                }
                onClicked: {
                    page.current = modelData.value
                    page.picked(modelData.value)
                    page.back()
                }
            }
        }
    }

    Label {
        visible: page.note.length > 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(12)
        text: page.note
        size: 14
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
}
