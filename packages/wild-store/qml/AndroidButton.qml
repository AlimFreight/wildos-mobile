import QtQuick
import Wild.Ui
import WildStore

// The action at the end of an Android row, drawn as GetButton draws it:
// Get, then the job's progress filling it in the accent (tap to stop),
// then Open in the accent, or View for Android apps itself, which has
// nothing to open. Greyed and untappable while enabled is false.
Item {
    id: button
    property bool working: false
    property bool stoppable: true
    property bool installed: false
    property bool opens: false
    property real progress: -1
    property string name
    property string workText: qsTr("Installing")
    signal getClicked()
    signal stopClicked()
    signal openClicked()

    readonly property string label: working ? workText
        : installed ? (opens ? qsTr("Open") : qsTr("View"))
        : qsTr("Get")
    readonly property bool accented: !working && installed && opens

    implicitHeight: Theme.u(36)
    implicitWidth: Math.max(Theme.u(76), text.implicitWidth + Theme.u(28))
    opacity: enabled ? 1 : 0.4
    Behavior on implicitWidth { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
    Accessible.role: Accessible.Button
    Accessible.name: working ? qsTr("Stop") : label + " " + name

    Rectangle {
        id: ground
        anchors.fill: parent
        radius: Theme.u(10)
        clip: true
        color: button.accented ? Theme.accent : "#2a2e36"

        Rectangle {
            visible: button.working
            height: parent.height
            width: button.progress >= 0 ? parent.width * Math.max(0.04, button.progress) : parent.width * 0.35
            x: button.progress >= 0 ? 0 : sweep.offset
            color: Theme.accent
            Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
        }
        QtObject { id: sweep; property real offset: 0 }
        NumberAnimation {
            target: sweep
            property: "offset"
            from: -ground.width * 0.35
            to: ground.width
            duration: 1100
            loops: Animation.Infinite
            running: button.working && button.progress < 0 && !Theme.reducedMotion
        }
    }

    Label {
        id: text
        anchors.centerIn: parent
        text: button.label
        size: 14
        weight: 700
        color: button.accented ? "#13161b" : Theme.textPrimary
    }

    Pressable {
        anchors.fill: parent
        enabled: button.enabled
        radius: Theme.u(10)
        washOpacity: 0.06
        onClicked: {
            if (button.working) {
                if (button.stoppable) button.stopClicked()
            } else if (!button.installed) {
                button.getClicked()
            } else {
                button.openClicked()
            }
        }
    }
}
