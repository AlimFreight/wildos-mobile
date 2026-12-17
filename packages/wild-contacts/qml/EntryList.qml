import QtQuick
import Wild.Ui

// Numbers, emails or addresses being edited: each a label chip (tap to
// change it), a field, and a button to remove it; then "Add".
Column {
    id: list
    property var entries: []
    property var labels: []
    property string placeholder
    property string addText
    property int hints: Qt.ImhNone
    spacing: Theme.u(10)

    function update(i, key, value) {
        const copy = entries.slice()
        copy[i] = Object.assign({}, copy[i])
        copy[i][key] = value
        entries = copy
    }

    Repeater {
        model: list.entries.length
        Row {
            id: entry
            required property int index
            width: list.width
            spacing: Theme.u(8)
            Rectangle {
                width: Theme.u(92)
                height: Theme.u(56)
                radius: Theme.u(Theme.radiusControl)
                color: Theme.controlFill
                Label {
                    anchors.centerIn: parent
                    width: parent.width - Theme.u(16)
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: list.entries[entry.index] ? list.entries[entry.index].label : ""
                    size: 15
                    weight: 500
                }
                Pressable {
                    anchors.fill: parent
                    radius: parent.radius
                    Accessible.name: qsTr("Change label")
                    onClicked: {
                        const now = list.labels.indexOf(list.entries[entry.index].label)
                        list.update(entry.index, "label", list.labels[(now + 1) % list.labels.length])
                    }
                }
            }
            TextField {
                width: entry.width - Theme.u(92 + 44 + 16)
                placeholder: list.placeholder
                inputMethodHints: list.hints
                text: list.entries[entry.index] ? list.entries[entry.index].value : ""
                onTextChanged: if (list.entries[entry.index] && list.entries[entry.index].value !== text) list.update(entry.index, "value", text)
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                path: "M5 12h14"
                iconColor: Theme.textDestructive
                label: qsTr("Remove")
                onClicked: {
                    const copy = list.entries.slice()
                    copy.splice(entry.index, 1)
                    list.entries = copy
                }
            }
        }
    }
    Rectangle {
        width: list.width
        height: Theme.u(52)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.controlFill
        Row {
            anchors.centerIn: parent
            spacing: Theme.u(8)
            Icon { name: "plus"; size: 18; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
            Label { text: list.addText; size: 15; weight: 600; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
        }
        Pressable {
            anchors.fill: parent
            radius: parent.radius
            onClicked: list.entries = list.entries.concat([{ label: list.labels[0], value: "" }])
        }
    }
}
