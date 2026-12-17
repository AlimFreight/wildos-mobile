import QtQuick
import Wild.Ui
import WildSettings.Backend

// Display and text size: brightness (logind), text size (style.conf
// textScale, followed by the shell and Wild OS apps), how
// soon the screen turns off, dark theme (style.conf appearance) and
// rotation (shell.conf rotationLocked, the pull-down's Rotate tile).
Page {
    id: page
    title: qsTr("Display and text size")

    readonly property var timeouts: [
        { value: "15", label: qsTr("15 seconds") }, { value: "30", label: qsTr("30 seconds") },
        { value: "60", label: qsTr("1 minute") },
        { value: "120", label: qsTr("2 minutes") }, { value: "300", label: qsTr("5 minutes") },
        { value: "600", label: qsTr("10 minutes") }, { value: "0", label: qsTr("Never") }
    ]
    function timeoutName(s) {
        for (let i = 0; i < timeouts.length; ++i) {
            if (timeouts[i].value === String(s)) return timeouts[i].label
        }
        return qsTr("%1 seconds").arg(s)
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Brightness") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 8
        Item {
            visible: Device.hasBacklight
            width: parent.width
            height: Theme.u(56)
            Icon { id: sun; anchors.verticalCenter: parent.verticalCenter; name: "sun"; size: 22 }
            Slider {
                anchors.left: sun.right
                anchors.leftMargin: Theme.u(12)
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                from: 1; to: 100; stepSize: 1
                value: Device.brightness
                onMoved: (v) => Device.setBrightness(Math.round(v))
            }
        }
        ListRow {
            visible: !Device.hasBacklight
            icon: "sun"
            title: qsTr("Not adjustable")
            subtitle: qsTr("This screen does not let Wild OS change its brightness.")
            chevron: false
            interactive: false
            minHeight: 66
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Text size") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 12
        Column {
            width: parent.width
            spacing: Theme.u(8)
            Label {
                width: parent.width
                text: qsTr("Make everything bigger. Wild OS apps and the home screen follow this size.")
                size: 16
                wrapMode: Text.WordWrap
            }
            Item {
                width: parent.width
                height: Theme.u(44)
                Label { id: small; anchors.verticalCenter: parent.verticalCenter; text: "A"; size: 14; weight: 600 }
                Slider {
                    id: textSlider
                    anchors.left: small.right
                    anchors.leftMargin: Theme.u(12)
                    anchors.right: big.left
                    anchors.rightMargin: Theme.u(12)
                    anchors.verticalCenter: parent.verticalCenter
                    from: 1.0; to: 1.3; stepSize: 0.1
                    value: Style.textScale
                    onReleased: (v) => Style.textScale = Math.round(v * 10) / 10
                }
                Label { id: big; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: "A"; size: 22; weight: 600 }
            }
            Label {
                text: Math.round(Style.textScale * 100) === 100 ? qsTr("Standard") : qsTr("%1% bigger").arg(Math.round(Style.textScale * 100) - 100)
                size: 14
                color: Theme.textSecondary
            }
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Screen") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "timer"
            title: qsTr("Screen turns off")
            value: page.timeoutName(Device.screenOffSeconds)
            minHeight: 66
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("Turn off the screen after"), options: page.timeouts,
                    current: String(Device.screenOffSeconds),
                    note: qsTr("The screen dims a few seconds before. When the phone locks is in Privacy and security.")
                })
                p.picked.connect((v) => Device.setScreenOffSeconds(parseInt(v)))
            }
        }
        SwitchRow {
            objectName: "display-dark"
            icon: "moon"
            title: qsTr("Dark theme")
            subtitle: Style.appearance === "auto" ? qsTr("Follows the time of day") : qsTr("Dark backgrounds, easier on the eyes at night")
            checked: Style.appearance !== "light"
            onToggled: (on) => Style.appearance = on ? "dark" : "light"
        }
        SwitchRow {
            objectName: "display-rotate"
            icon: "rotate"
            title: qsTr("Auto-rotate screen")
            subtitle: qsTr("Turn the screen when you turn the phone")
            checked: shellConf.revision >= 0 && !shellConf.boolValue("rotationLocked", true)
            onToggled: (on) => shellConf.setValue("rotationLocked", !on)
        }
        SwitchRow {
            objectName: "display-doubletap"
            // Only where the compositor reads touch with the panel off.
            visible: Sys.shellCan("doubleTapWake")
            glyph: "gesture"
            title: qsTr("Double-tap to wake")
            subtitle: qsTr("Tap the screen twice while it is off to see the lock screen")
            checked: shellConf.revision >= 0 && shellConf.boolValue("power/doubleTapWake", true)
            onToggled: (on) => shellConf.setValue("power/doubleTapWake", on)
        }
        SwitchRow {
            objectName: "display-tap-wake"
            // Not on the board's tree, which has Double tap to wake only:
            // this is a single tap the touch controller hears with the
            // panel off, as Pixel's Tap to check phone.
            glyph: "gesture"
            title: qsTr("Tap to wake")
            subtitle: qsTr("Tap the screen while it is off to see the lock screen")
            checked: shellConf.revision >= 0 && shellConf.boolValue("power/tapToWake", true)
            onToggled: (on) => shellConf.setValue("power/tapToWake", on)
        }
        SwitchRow {
            objectName: "display-wake-notifications"
            icon: "bell"
            title: qsTr("Wake for notifications")
            subtitle: qsTr("The lock screen lights for a few seconds when one arrives")
            checked: shellConf.revision >= 0 && shellConf.boolValue("power/wakeForNotifications", true)
            onToggled: (on) => shellConf.setValue("power/wakeForNotifications", on)
        }
    }

    Heading { text: qsTr("Easier to see") }

    Group {
        GlyphRow {
            glyph: "accessibility"
            title: qsTr("Bold text, contrast and motion")
            subtitle: qsTr("In Accessibility")
            onClicked: page.pageStack.push(Qt.resolvedUrl("AccessibilityPage.qml"))
        }
    }

    IniFile { id: shellConf; name: "shell" }
}
