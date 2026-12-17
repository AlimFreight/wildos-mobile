import QtQuick
import Wild.Ui
import WildSettings.Backend

// About phone: the model, the Wild OS Mobile version and build from
// /etc/os-release, the kernel, encryption, and the legal notices.
Page {
    id: page
    title: qsTr("About phone")

    readonly property bool emulator: /QEMU|KVM|Virtual|Bochs|Standard PC/i.test(Device.model)
    readonly property string osName: Sys.osRelease("NAME")
    readonly property string osVersion: Sys.osRelease("VERSION")
    readonly property string build: Sys.osRelease("BUILD_ID") || Sys.osRelease("IMAGE_VERSION") || Device.wildVersion
    property bool copied: false

    component Fact: ListRow {
        iconStyle: "plain"
        titleWeight: 400
        chevron: false
        interactive: false
    }

    Gap { size: 16 }

    Group {
        Fact {
            objectName: "about-model"
            icon: "phone"
            title: qsTr("Model")
            value: page.emulator ? qsTr("Emulator") : (Device.model.length > 0 ? Device.model : qsTr("Unknown"))
        }
        Fact {
            objectName: "about-version"
            icon: "info"
            title: page.osName.length > 0 ? page.osName : qsTr("Wild OS Mobile")
            value: page.osVersion.length > 0 ? page.osVersion : qsTr("Development build")
        }
        Fact {
            icon: "download"
            title: qsTr("Build")
            value: page.build.length > 0 ? page.build : qsTr("Not recorded")
        }
        Fact {
            icon: "power"
            title: qsTr("Kernel")
            value: Device.kernel
        }
        Fact {
            icon: "lock"
            title: qsTr("Storage encryption")
            value: Device.encrypted ? qsTr("On") : qsTr("Off")
        }
        Fact {
            icon: "shield"
            title: qsTr("Support")
            value: page.emulator ? qsTr("Supported, for development") : qsTr("Experimental")
        }
    }

    Gap { size: 12 }

    Group {
        ListRow {
            iconStyle: "plain"; icon: "folder"; titleWeight: 400
            objectName: "about-legal"
            title: qsTr("Legal information")
            onClicked: page.pageStack.push(Qt.resolvedUrl("LegalPage.qml"))
        }
        ListRow {
            iconStyle: "plain"; icon: "shield"; titleWeight: 400
            title: qsTr("What Wild OS can and can't protect you from")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ProtectionInfoPage.qml"))
        }
        ListRow {
            iconStyle: "plain"; icon: "restart"; titleWeight: 400
            title: qsTr("Show the welcome again")
            onClicked: page.pageStack.replaceAll(Qt.resolvedUrl("Welcome.qml"), { exitOnFinish: false })
        }
    }
}
