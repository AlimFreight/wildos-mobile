import QtQuick
import Wild.Ui
import WildSettings.Backend

// Privacy and security (Privacy.dc.html).
Page {
    id: page
    title: qsTr("Privacy and security")

    Component.onCompleted: Protection.refresh()

    function resourceSummary(resource, allowed, revision) {
        if (!allowed) {
            return qsTr("Off for all apps")
        }
        const perms = Protection.appPermissions(resource)
        const on = perms.filter(p => p.value === "allow").map(p => Apps.name(p.appId))
        if (on.length === 1) return qsTr("On for %1 only").arg(on[0])
        if (on.length > 1) return qsTr("On for %1 apps").arg(on.length)
        return qsTr("Apps ask first")
    }

    // Re-read the permission store when it changes.
    readonly property int rev: Protection.permissionsRevision

    Gap { size: 16 }

    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        tone: Protection.allProtected && Device.encrypted ? "protected" : "attention"
        title: Protection.allProtected && Device.encrypted ? qsTr("Your phone is protected") : qsTr("Some protection is off")
        body: {
            if (!Device.encrypted) return qsTr("This phone's storage is not encrypted.")
            if (!Protection.allProtected) return qsTr("Turn the switches below back on to keep your phone safe.")
            const listening = Style.cameraAllowed || Style.microphoneAllowed || Style.locationAllowed
            return Updates.available === 0 && !listening ? qsTr("Encrypted, up to date, and nothing is listening")
                 : Updates.available > 0 ? qsTr("Encrypted. Updates are ready to install.")
                 : qsTr("Encrypted and up to date")
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("What apps can use") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "camera"; title: qsTr("Camera"); minHeight: 66
            subtitle: page.resourceSummary("camera", Style.cameraAllowed, page.rev)
            onClicked: page.pageStack.push(Qt.resolvedUrl("PermissionPage.qml"), { resource: "camera" })
        }
        ListRow {
            icon: "microphone"; title: qsTr("Microphone"); minHeight: 66
            subtitle: page.resourceSummary("microphone", Style.microphoneAllowed, page.rev)
            onClicked: page.pageStack.push(Qt.resolvedUrl("PermissionPage.qml"), { resource: "microphone" })
        }
        ListRow {
            icon: "location"; title: qsTr("Location"); minHeight: 66
            subtitle: page.resourceSummary("location", Style.locationAllowed, page.rev)
            onClicked: page.pageStack.push(Qt.resolvedUrl("PermissionPage.qml"), { resource: "location" })
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Screen lock") }
    Gap { size: 4 }

    // The shell's lock behaviour (behaviour spec, Screen timeout and
    // dimming), in shell.conf.
    readonly property var lockAfterOptions: [
        { value: "0", label: qsTr("Immediately") }, { value: "5", label: qsTr("After 5 seconds") },
        { value: "30", label: qsTr("After 30 seconds") }, { value: "60", label: qsTr("After 1 minute") },
        { value: "300", label: qsTr("After 5 minutes") }
    ]
    function lockAfterName(v) {
        for (const o of lockAfterOptions) if (o.value === String(v)) return o.label
        return lockAfterOptions[1].label
    }
    IniFile { id: shellConf; name: "shell" }

    Group {
        GlyphRow {
            objectName: "privacy-change-pin"
            icon: "lock"
            title: qsTr("Change PIN")
            subtitle: qsTr("The PIN that unlocks the phone and its keyring")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ChangePinPage.qml"))
        }
        // Only where the sensor works (Fingerprint.available).
        GlyphRow {
            objectName: "privacy-fingerprint"
            visible: Fingerprint.available
            icon: "key"
            title: qsTr("Fingerprint")
            value: Fingerprint.fingers.length === 0 ? qsTr("Not set up")
                 : Fingerprint.fingers.length === 1 ? qsTr("1 fingerprint")
                 : qsTr("%1 fingerprints").arg(Fingerprint.fingers.length)
            onClicked: page.pageStack.push(Qt.resolvedUrl("FingerprintPage.qml"))
        }
        ListRow {
            objectName: "privacy-lock-after"
            icon: "timer"
            title: qsTr("Lock after the screen turns off")
            value: page.lockAfterName(shellConf.revision >= 0 ? shellConf.value("power/lockAfter", 5) : 5)
            onClicked: {
                const p = page.pageStack.push(Qt.resolvedUrl("ChoicePage.qml"), {
                    title: qsTr("Lock after the screen turns off"), options: page.lockAfterOptions,
                    current: String(shellConf.value("power/lockAfter", 5)),
                    note: qsTr("Turn the screen back on within this time and the PIN is not needed. It always is after a restart, after Lockdown, and once 48 hours have passed since you last typed it.")
                })
                p.picked.connect((v) => shellConf.setValue("power/lockAfter", parseInt(v)))
            }
        }
        SwitchRow {
            objectName: "privacy-auto-confirm"
            // Only a PIN of 6 or more digits can confirm itself.
            visible: shellConf.revision >= 0 && Number(shellConf.value("lock/pinLength", 0)) >= 6
            icon: "lock"
            title: qsTr("Unlock without OK")
            subtitle: qsTr("The PIN is checked as its last digit is typed")
            checked: shellConf.revision >= 0 && shellConf.boolValue("lock/autoConfirm", true)
            onToggled: (on) => shellConf.setValue("lock/autoConfirm", on)
        }
        SwitchRow {
            objectName: "privacy-power-locks"
            icon: "power"
            title: qsTr("Power button locks instantly")
            subtitle: qsTr("Off: the power button waits as long as the screen timeout does")
            checked: shellConf.revision >= 0 && shellConf.boolValue("power/powerKeyLocks", true)
            onToggled: (on) => shellConf.setValue("power/powerKeyLocks", on)
        }
        SwitchRow {
            objectName: "privacy-pin-power-off"
            icon: "lock"
            title: qsTr("Require PIN to power off")
            subtitle: qsTr("Power off and Restart ask for the PIN while the phone is locked")
            checked: shellConf.revision >= 0 && shellConf.boolValue("power/pinToPowerOff", false)
            onToggled: (on) => shellConf.setValue("power/pinToPowerOff", on)
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Protection") }
    Gap { size: 4 }

    component ProtectionRow: ListRow {
        id: prow
        property string what
        property bool on
        property bool available: true
        minHeight: 66
        chevron: false
        enabled: available
        onClicked: Protection.set(what, !on)
        Switch {
            checked: prow.on
            busy: Protection.busy === prow.what
            onToggled: (c) => Protection.set(prow.what, c)
        }
    }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ProtectionRow {
            icon: "usb"; what: "usb-lock"
            // Hidden until the hardening layer brings USB blocking back (USBGuard is
            // not in the image while the OS is built out without Kicksecure).
            visible: Protection.usbLockAvailable
            title: qsTr("Block USB when locked")
            subtitle: available ? qsTr("Only charging works") : qsTr("USBGuard is not installed")
            on: Protection.usbLock; available: Protection.usbLockAvailable
        }
        ProtectionRow {
            icon: "restart"; what: "restart-locked"
            visible: Protection.restartAvailable
            title: qsTr("Restart if locked a long time")
            subtitle: qsTr("After %1 hours, so keys clear").arg(Protection.restartHours)
            on: Protection.restartWhenLocked; available: Protection.restartAvailable
        }
        ProtectionRow {
            icon: "wifi"; what: "private-mac"
            title: qsTr("Private Wi-Fi address")
            subtitle: qsTr("A different one for each network")
            on: Protection.privateWifiAddress
        }
        ProtectionRow {
            icon: "firewall"; what: "firewall"
            title: qsTr("Block incoming connections")
            subtitle: qsTr("Nothing can reach in uninvited")
            on: Protection.firewall; available: Protection.firewallAvailable
        }
    }

    Label {
        visible: Protection.error.length > 0
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: Protection.error
        size: 14
        color: Theme.privacyOn
        wrapMode: Text.WordWrap
    }

    Gap { size: 16 }

    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.max(Theme.u(44), link.implicitHeight)
        Row {
            id: link
            x: Theme.u(22)
            width: parent.width - 2 * x
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.u(6)
            Label {
                width: Math.min(implicitWidth, link.width - Theme.u(26))
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("What Wild OS can and can't protect you from")
                size: 15
                weight: 500
                wrapMode: Text.WordWrap
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevron"
                size: 20
                opacity: 0.6
            }
        }
        Pressable {
            anchors.fill: parent
            onClicked: page.pageStack.push(Qt.resolvedUrl("ProtectionInfoPage.qml"))
        }
    }
}
