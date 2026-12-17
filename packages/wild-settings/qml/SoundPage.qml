import QtQuick
import Wild.Ui
import WildSettings.Backend

// Sound and vibration: media volume and mute (WirePlumber) and what the
// phone does when it rings (feedbackd's profile).
Page {
    id: page
    title: qsTr("Sound and vibration")

    Component.onCompleted: Sound.refresh()

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Volume") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 8
        Item {
            width: parent.width
            height: Theme.u(56)
            visible: Sound.available
            Icon {
                id: speaker
                anchors.verticalCenter: parent.verticalCenter
                name: Sound.muted || Sound.volume === 0 ? "speakerOff" : "speaker"
                size: 22
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.u(11)
                    onClicked: Sound.setMuted(!Sound.muted)
                }
            }
            Slider {
                anchors.left: speaker.right
                anchors.leftMargin: Theme.u(12)
                anchors.right: percent.left
                anchors.rightMargin: Theme.u(8)
                anchors.verticalCenter: parent.verticalCenter
                from: 0; to: 100; stepSize: 1
                value: Sound.muted ? 0 : Sound.volume
                onMoved: (v) => Sound.setVolume(Math.round(v))
            }
            Label {
                id: percent
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.u(44)
                horizontalAlignment: Text.AlignRight
                text: Sound.muted ? qsTr("Off") : Sound.volume + "%"
                size: 15
                color: Theme.textSecondary
            }
        }
        ListRow {
            visible: Sound.available
            icon: "speakerOff"
            title: qsTr("Mute")
            subtitle: Sound.outputName.length > 0 ? Sound.outputName : qsTr("The speaker")
            chevron: false
            minHeight: 66
            onClicked: Sound.setMuted(!Sound.muted)
            Switch { checked: Sound.muted; onToggled: (c) => Sound.setMuted(c) }
        }
        ListRow {
            visible: !Sound.available
            icon: "speakerOff"
            title: qsTr("No speaker found")
            subtitle: qsTr("Wild OS cannot find a sound output on this phone.")
            chevron: false
            interactive: false
            minHeight: 66
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("When the phone rings") }
    Gap { size: 4 }

    ListGroup {
        visible: Sound.hasRingMode
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: [
                { value: "full", icon: "speaker", title: qsTr("Ring and vibrate"), detail: qsTr("Sounds and vibration for calls, messages and alerts") },
                { value: "quiet", icon: "vibrate", title: qsTr("Vibrate only"), detail: qsTr("No sounds, the phone still buzzes") },
                { value: "silent", icon: "moon", title: qsTr("Silent"), detail: qsTr("No sounds and no vibration") }
            ]
            delegate: ListRow {
                required property var modelData
                icon: modelData.icon
                title: modelData.title
                subtitle: modelData.detail
                minHeight: 66
                chevron: false
                onClicked: Sound.setRingMode(modelData.value)
                Icon {
                    visible: Sound.ringMode === modelData.value
                    name: "check"
                    size: 22
                    color: Theme.accent
                }
            }
        }
    }

    Label {
        visible: !Sound.hasRingMode
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("Ring and vibration settings need feedbackd, which is not running.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Heading { text: qsTr("Quiet times") }

    Group {
        GlyphRow {
            icon: "moon"
            title: qsTr("Do not disturb")
            subtitle: qsTr("In Modes, with schedules and bedtime")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ModesPage.qml"))
        }
        GlyphRow {
            glyph: "keyboard"
            title: qsTr("Keyboard vibration")
            subtitle: qsTr("In Keyboard")
            onClicked: page.pageStack.push(Qt.resolvedUrl("KeyboardPage.qml"))
        }
    }
}
