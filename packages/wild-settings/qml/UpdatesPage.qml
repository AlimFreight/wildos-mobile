import QtQuick
import Wild.Ui
import WildSettings.Backend

// Updates. The whole system updates as one signed image, downloaded in the
// background into the half of the phone that is not running; a restart
// switches over, and the phone goes back by itself if the new system does
// not start properly (docs/updates.md). Apps update through the Store.
Page {
    id: page
    title: qsTr("Updates")
    // Pull to refresh is the real check, also where updates are not set up:
    // the helper then says so.
    refreshable: Updates.toolAvailable
    refreshing: Updates.state === "checking"
    onRefresh: Updates.check()

    readonly property bool offered: Updates.available > 0
    readonly property bool downloading: Updates.state === "downloading" || Updates.installing
    readonly property bool ready: Updates.state === "ready"
    readonly property bool checkFailed: Updates.checkStatus === "error"

    Gap { size: 16 }

    Banner {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        tone: !Updates.supported ? "info"
            : Updates.resultFailed || page.offered || page.ready || page.checkFailed ? "attention" : "protected"
        title: !Updates.supported ? qsTr("Updates are not set up")
             : Updates.state === "checking" ? qsTr("Checking for updates")
             : Updates.installing ? qsTr("Installing the update")
             : page.downloading ? qsTr("Downloading the update")
             : page.ready ? qsTr("Restart to update")
             : page.checkFailed ? qsTr("Couldn't check for updates")
             : Updates.available > 1 ? qsTr("%1 updates available").arg(Updates.available)
             : page.offered ? qsTr("Update available")
             : Updates.resultFailed ? qsTr("Back on the previous version")
             : !Updates.everChecked ? qsTr("Not checked yet")
             : qsTr("Wild OS is up to date")
        body: !Updates.supported ? qsTr("This build of Wild OS does not update itself.")
            : Updates.installing ? qsTr("You can keep using the phone while it installs.")
            : page.downloading ? qsTr("You can keep using the phone, or leave this page. %1% done.").arg(Updates.progress)
            : page.ready ? qsTr("%1 is ready. It takes about a minute, and everything stays as it is.").arg(Updates.updateVersion)
            : page.checkFailed ? Updates.error
            : Updates.result.length > 0 ? Updates.result
            : qsTr("Last checked: %1").arg(Updates.lastChecked)
    }

    Label {
        visible: Updates.error.length > 0 && !page.downloading && !page.checkFailed
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(10)
        text: Updates.error
        size: 14
        color: Theme.privacyOn
        wrapMode: Text.WordWrap
    }

    // Download progress: the thin bar the banner talks about.
    Item {
        visible: page.downloading
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        height: Theme.u(4 + 16)
        Rectangle {
            id: track
            y: Theme.u(16)
            width: parent.width
            height: Theme.u(4)
            radius: height / 2
            color: Theme.surface3
            Rectangle {
                width: Math.max(height, parent.width * Updates.progress / 100)
                height: parent.height
                radius: height / 2
                color: Theme.accent
                Behavior on width { enabled: !Theme.reducedMotion;
                    SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 }
                }
            }
        }
    }

    Gap { size: 16 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: page.offered || page.ready
        text: page.ready ? qsTr("Restart to update")
            : Updates.installing ? qsTr("Installing")
            : page.downloading ? qsTr("Downloading")
            : Updates.toolAvailable ? (Updates.updateSize.length > 0 ? qsTr("Install, %1").arg(Updates.updateSize) : qsTr("Install"))
            : Updates.updateSize.length > 0 ? qsTr("Download, %1").arg(Updates.updateSize)
            : qsTr("Download")
        busy: page.downloading
        onClicked: page.ready ? Updates.restart() : Updates.toolAvailable ? Updates.install() : Updates.download()
    }

    Gap { size: 12; visible: page.offered || page.ready }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: !page.ready
        style: "secondary"
        size: "medium"
        text: Updates.state === "checking" ? qsTr("Checking") : qsTr("Check now")
        busy: Updates.state === "checking"
        enabled: !page.downloading && Updates.toolAvailable
        opacity: Updates.toolAvailable ? 1 : 0.45
        onClicked: Updates.check()
    }
    Label {
        visible: !Updates.toolAvailable
        x: Theme.u(22)
        width: parent.width - 2 * x
        topPadding: Theme.u(8)
        text: qsTr("Checking needs the wild-update tool, which is not on this phone.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 20; visible: page.offered && Updates.notes.length > 0 }
    SectionHeader {
        x: Theme.u(22)
        visible: page.offered && Updates.notes.length > 0
        text: qsTr("What's new in %1").arg(Updates.updateVersion)
    }
    Gap { size: 4; visible: page.offered && Updates.notes.length > 0 }

    // Release notes are sentences, so they wrap in full rather than being
    // cut to a row's two lines.
    ListGroup {
        visible: page.offered && Updates.notes.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        verticalPadding: 14
        Column {
            width: parent.width
            spacing: Theme.u(10)
            Repeater {
                model: Updates.notes
                delegate: Label {
                    required property string modelData
                    width: parent.width
                    text: modelData
                    size: Theme.typeValue
                    color: Theme.textBody
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    Gap { size: 20; visible: Updates.supported }
    SectionHeader { x: Theme.u(22); visible: Updates.supported; text: qsTr("Automatic") }
    Gap { size: 4; visible: Updates.supported }

    ListGroup {
        visible: Updates.supported
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            icon: "restart"
            title: qsTr("Install overnight")
            subtitle: qsTr("Between 1 and 5 am, while charging and not in use")
            minHeight: 66
            chevron: false
            onClicked: Updates.night = !Updates.night
            Switch {
                checked: Updates.night
                onToggled: (c) => Updates.night = c
            }
        }
    }

    Gap { size: 20 }
    SectionHeader { x: Theme.u(22); text: qsTr("Installed") }
    Gap { size: 4 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        ListRow {
            iconStyle: "plain"; icon: "shield"; titleWeight: 400; chevron: false; interactive: false
            title: Updates.installedName.length > 0 ? Updates.installedName : qsTr("Wild OS")
            value: Updates.installedVersion.length > 0 ? Updates.installedVersion : qsTr("Development build")
        }
        ListRow {
            visible: Updates.previousVersion.length > 0
            iconStyle: "plain"; icon: "restart"; titleWeight: 400; chevron: false; interactive: false
            title: qsTr("Previous version")
            subtitle: qsTr("Kept so the phone can go back to it")
            value: Updates.previousVersion
        }
        ListRow {
            iconStyle: "plain"; icon: "info"; titleWeight: 400; chevron: false; interactive: false
            title: qsTr("Kernel")
            value: Device.kernel
        }
    }

    Gap { size: 12 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("Apps update through the Store.")
        size: Theme.typeSecondary
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    Gap { size: 24 }
}
