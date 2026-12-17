import QtQuick
import Wild.Ui
import WildSettings.Backend

// Fingerprint ("Fingerprint settings" board): the fingers added, each with
// Rename and Delete, Add a fingerprint (up to 5), and what a finger may do.
// The PIN is asked for first, as for every change to how the phone
// unlocks (behaviour spec, Fingerprint setup). Only reached where the
// sensor works (Fingerprint.available).
//
// The board's "Approve in apps" and "Use with the screen off" are not here
// yet: nothing on the phone acts on them, and a switch that does nothing is
// worse than none.
Page {
    id: page
    objectName: "fingerprint-page"
    title: qsTr("Fingerprint")

    property bool unlocked: false
    property bool askPin: true
    // The finger whose options are open.
    property string chosen: ""
    property bool confirmDelete: false

    Component.onCompleted: Fingerprint.refresh()
    IniFile { id: shellConf; name: "shell" }

    readonly property var fingers: Fingerprint.fingers

    // The board's rows: a 40 point rounded tile, a 16 point title, then
    // whatever sits at the end.
    component BoardRow: Item {
        id: brow
        property bool showDivider: false
        property alias tile: tileContent.data
        property string text
        property color textColour: Theme.textPrimary
        property int weight: 500
        property real minHeight: 66
        property bool tappable: false
        property color tileColour: "#1d1f21"
        default property alias trailing: trail.data
        signal clicked()
        width: parent ? parent.width : 0
        height: Theme.u(minHeight)
        Rectangle { visible: brow.showDivider; width: parent.width; height: 1; color: Theme.divider }
        Pressable {
            anchors.fill: parent
            anchors.leftMargin: -Theme.u(16)
            anchors.rightMargin: -Theme.u(16)
            enabled: brow.tappable
            onClicked: brow.clicked()
        }
        Rectangle {
            id: tileBox
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.u(40)
            height: width
            radius: Theme.u(12)
            color: brow.tileColour
            Item { id: tileContent; anchors.fill: parent }
        }
        Label {
            anchors.left: tileBox.right
            anchors.leftMargin: Theme.u(14)
            anchors.right: trail.left
            anchors.rightMargin: Theme.u(8)
            anchors.verticalCenter: parent.verticalCenter
            text: brow.text
            size: 16
            weight: brow.weight
            color: brow.textColour
            elide: Text.ElideRight
        }
        Row {
            id: trail
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Item {
        width: page.width
        height: page.unlocked ? content.height : 0
        visible: page.unlocked
        Column {
            id: content
            width: parent.width

            Gap { size: 20 }
            SectionHeader { x: Theme.u(22); text: qsTr("Your fingerprints") }
            Gap { size: 6 }
            Group {
                Repeater {
                    model: page.fingers
                    BoardRow {
                        required property var modelData
                        objectName: "finger-" + modelData.finger
                        text: modelData.name
                        tile: FingerprintMark { anchors.centerIn: parent; size: Theme.u(22); color: Theme.textPrimary }
                        Item {
                            width: Theme.u(40)
                            height: width
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Options for %1").arg(modelData.name)
                            Icon {
                                anchors.centerIn: parent
                                size: 20
                                path: "M5 10.8a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4zM12 10.8a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4zM19 10.8a1.2 1.2 0 1 1 0 2.4a1.2 1.2 0 1 1 0-2.4z"
                            }
                            Pressable {
                                anchors.fill: parent
                                onClicked: page.chosen = modelData.finger
                            }
                        }
                    }
                }
                BoardRow {
                    objectName: "fingerprint-add"
                    visible: page.fingers.length < Fingerprint.maxFingers
                    minHeight: 60
                    tappable: !Fingerprint.busy
                    text: qsTr("Add a fingerprint")
                    weight: 600
                    textColour: Theme.accentText
                    tileColour: Qt.rgba(1, 176 / 255, 143 / 255, 0.12)
                    tile: Icon { anchors.centerIn: parent; name: "plus"; size: 20; color: Theme.accentText }
                    onClicked: page.pageStack.push(Qt.resolvedUrl("FingerprintSetupPage.qml"))
                }
            }

            Gap { size: 20 }
            SectionHeader { x: Theme.u(22); text: qsTr("Use fingerprint to") }
            Gap { size: 6 }
            Group {
                BoardRow {
                    id: unlockRow
                    objectName: "fingerprint-unlock"
                    readonly property bool on: shellConf.revision >= 0 && shellConf.boolValue("fingerprint/unlock", true)
                    tappable: true
                    text: qsTr("Unlock the phone")
                    tile: Icon {
                        anchors.centerIn: parent; size: 20
                        path: "M7 10.5h10a2.5 2.5 0 0 1 2.5 2.5v5.5a2.5 2.5 0 0 1-2.5 2.5h-10a2.5 2.5 0 0 1-2.5-2.5v-5.5a2.5 2.5 0 0 1 2.5-2.5zM8 10.5V7a4 4 0 0 1 8 0v3.5M12 14.5v2.5"
                    }
                    onClicked: shellConf.setValue("fingerprint/unlock", !on)
                    Switch { checked: unlockRow.on; onToggled: (v) => shellConf.setValue("fingerprint/unlock", v) }
                }
            }

            Gap { size: 20 }
            SectionHeader { x: Theme.u(22); text: qsTr("Sensor") }
            Gap { size: 6 }
            Group {
                BoardRow {
                    id: sensorRow
                    objectName: "fingerprint-show-sensor"
                    readonly property bool on: shellConf.revision >= 0 && shellConf.boolValue("fingerprint/showSensor", true)
                    tappable: true
                    text: qsTr("Show the sensor")
                    tile: Icon {
                        anchors.centerIn: parent; size: 20
                        path: "M12 9a3 3 0 1 1 0 6a3 3 0 1 1 0-6zM12 2v3M12 19v3M2 12h3M19 12h3"
                    }
                    onClicked: shellConf.setValue("fingerprint/showSensor", !on)
                    Switch { checked: sensorRow.on; onToggled: (v) => shellConf.setValue("fingerprint/showSensor", v) }
                }
            }
            Note {
                text: qsTr("After a restart, after Lockdown and once 48 hours have passed, the phone asks for your PIN first. Fingerprints never leave the phone.")
            }
        }
    }

    Connections {
        target: Fingerprint
        function onRemoved() { page.chosen = "" }
    }

    overlay: [
        PinSheet {
            open: page.askPin
            reason: qsTr("Enter your PIN to change fingerprints.")
            onUnlocked: {
                page.askPin = false
                page.unlocked = true
            }
            onClosed: {
                if (!page.unlocked) page.back()
                page.askPin = false
            }
        },
        Sheet {
            id: options
            open: page.chosen !== "" && !page.confirmDelete
            height: Theme.u(260)
            anchors.left: parent ? parent.left : undefined
            anchors.right: parent ? parent.right : undefined
            anchors.bottom: parent ? parent.bottom : undefined
            onClosed: page.chosen = ""
            Label {
                width: parent.width
                text: page.chosen !== "" ? Fingerprint.name(page.chosen) : ""
                size: 22
                weight: 600
                elide: Text.ElideRight
            }
            ListGroup {
                width: parent.width
                ListRow {
                    objectName: "fingerprint-rename"
                    icon: "text"
                    title: qsTr("Rename")
                    onClicked: {
                        const finger = page.chosen
                        page.chosen = ""
                        const p = page.pageStack.push(Qt.resolvedUrl("TextEntryPage.qml"), {
                            title: qsTr("Rename"), text: Fingerprint.name(finger), allowEmpty: false })
                        p.saved.connect((v) => Fingerprint.rename(finger, v))
                    }
                }
                ListRow {
                    objectName: "fingerprint-delete"
                    icon: "trash"
                    iconColor: Theme.textDestructive
                    title: qsTr("Delete")
                    titleColor: Theme.textDestructive
                    chevron: false
                    onClicked: page.confirmDelete = true
                }
            }
        },
        ConfirmSheet {
            open: page.confirmDelete
            title: qsTr("Delete %1?").arg(page.chosen !== "" ? Fingerprint.name(page.chosen) : "")
            body: qsTr("This finger will no longer unlock the phone.")
            confirmText: qsTr("Delete")
            busy: Fingerprint.busy
            onConfirmed: {
                page.confirmDelete = false
                Fingerprint.remove(page.chosen)
            }
            onCancelled: {
                page.confirmDelete = false
                page.chosen = ""
            }
        }
    ]
}
