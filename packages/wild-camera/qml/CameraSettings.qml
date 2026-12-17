import QtQuick
import Wild.Ui
import WildCamera.Backend

// The camera's settings, reached from the mode grid, in the OnePlus 6T's
// order (docs/gestures.md, Camera): General, Selfie, then Wild OS's video
// size and volume keys, and About. The 6T's location, watermark, HDR,
// Nightscape and Pro rows are left out: Wild OS never saves location, puts
// no mark on photos, and the Pixel's software ISP has no manual exposure
// for the rest yet. Each change is saved to camera.conf at once and the
// camera page follows it.
Page {
    id: settings
    title: qsTr("Camera settings")
    property Item camera

    readonly property var gridChoices: [
        { key: "none", title: qsTr("None") },
        { key: "3x3", title: qsTr("3 × 3") },
        { key: "4x4", title: qsTr("4 × 4") },
        { key: "golden", title: qsTr("Golden ratio") }
    ]
    function gridTitle(key) {
        const c = gridChoices.find(c => c.key === key)
        return c ? c.title : ""
    }

    component Choice: ListRow {
        id: choice
        property bool selected: false
        chevron: false
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: choice.selected
            name: "check"
            size: 20
            color: Theme.accent
        }
    }
    component Toggle: ListRow {
        id: toggle
        property bool checked: false
        signal turned(bool on)
        chevron: false
        onClicked: turned(!checked)
        Switch {
            anchors.verticalCenter: parent.verticalCenter
            checked: toggle.checked
            onToggled: toggle.turned(!toggle.checked)
        }
    }
    component Heading: SectionHeader {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
    }
    component Card: ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
    }

    Gap { size: 8 }
    Heading { text: qsTr("General") }
    Card {
        ListRow {
            width: parent.width
            title: qsTr("Custom modes")
            subtitle: qsTr("The modes under the viewfinder. Swipe up for all of them")
            chevron: true
            showDivider: true
            onClicked: settings.pageStack.push(modesPage, { camera: settings.camera })
        }
        Toggle {
            width: parent.width
            title: qsTr("Smart Content Detection")
            subtitle: qsTr("Read QR codes and barcodes in Photo and offer the link or text")
            checked: settings.camera.smartDetection
            showDivider: true
            onTurned: (on) => settings.camera.setSetting("smartDetection", on)
        }
        Toggle {
            width: parent.width
            title: qsTr("Shutter sound")
            checked: settings.camera.shutterSound
            showDivider: true
            onTurned: (on) => settings.camera.setSetting("shutterSound", on)
        }
        Toggle {
            width: parent.width
            title: qsTr("Quick capture")
            subtitle: qsTr("Take a photo as soon as a double press of the power button opens Camera")
            checked: settings.camera.quickCapture
            showDivider: true
            onTurned: (on) => settings.camera.setSetting("quickCapture", on)
        }
        ListRow {
            width: parent.width
            title: qsTr("Grid")
            value: settings.gridTitle(settings.camera.grid)
            chevron: true
            onClicked: settings.pageStack.push(gridPage, { camera: settings.camera })
        }
    }

    Gap { size: 8 }
    Heading { text: qsTr("Selfie") }
    Card {
        Toggle {
            width: parent.width
            title: qsTr("Mirrored photo")
            subtitle: qsTr("Save front camera photos as the viewfinder shows them")
            checked: settings.camera.mirrorFront
            onTurned: (on) => settings.camera.setSetting("mirrorFront", on)
        }
    }

    Gap { size: 8 }
    Heading { text: qsTr("Video") }
    Card {
        Choice {
            width: parent.width
            title: qsTr("1080p")
            subtitle: qsTr("Sharper, larger files")
            selected: settings.camera.videoLines === 1080
            showDivider: true
            onClicked: settings.camera.setSetting("videoLines", 1080)
        }
        Choice {
            width: parent.width
            title: qsTr("720p")
            subtitle: qsTr("Smaller files, cooler phone")
            selected: settings.camera.videoLines === 720
            onClicked: settings.camera.setSetting("videoLines", 720)
        }
    }

    Gap { size: 8 }
    Heading { text: qsTr("Buttons") }
    Card {
        Toggle {
            width: parent.width
            title: qsTr("Volume keys take a photo")
            subtitle: qsTr("Or start and stop a video")
            checked: settings.camera.volumeKeyShutter
            onTurned: (on) => settings.camera.setSetting("volumeKeyShutter", on)
        }
    }

    Gap { size: 8 }
    Heading { text: qsTr("Other") }
    Card {
        ListRow {
            width: parent.width
            title: qsTr("About")
            subtitle: qsTr("Version %1").arg(Qt.application.version)
            chevron: false
        }
    }

    Component {
        id: gridPage
        Page {
            id: gridSettings
            title: qsTr("Grid")
            property Item camera
            Gap { size: 8 }
            Card {
                Repeater {
                    model: settings.gridChoices
                    delegate: Choice {
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 0
                        title: modelData.title
                        selected: gridSettings.camera.grid === modelData.key
                        showDivider: index < settings.gridChoices.length - 1
                        onClicked: gridSettings.camera.setSetting("grid", modelData.key)
                    }
                }
            }
        }
    }

    Component {
        id: modesPage
        Page {
            id: modesSettings
            title: qsTr("Custom modes")
            property Item camera
            function toggle(key) {
                const now = camera.stripModes.slice()
                const at = now.indexOf(key)
                if (at >= 0) now.splice(at, 1)
                else now.push(key)
                // Kept in the grid's order, whatever order they were picked.
                camera.setSetting("modes", camera.modeKeys.filter(k => now.indexOf(k) >= 0))
            }
            Gap { size: 8 }
            Label {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.u(22)
                anchors.rightMargin: Theme.u(22)
                text: qsTr("Pick the modes to show under the viewfinder. Swipe up on the viewfinder for all of them.")
                size: 14
                color: Theme.textSecondary
                wrapMode: Text.WordWrap
            }
            Gap { size: 12 }
            Card {
                Repeater {
                    model: modesSettings.camera.modeKeys
                    delegate: Choice {
                        required property string modelData
                        required property int index
                        width: parent ? parent.width : 0
                        title: modesSettings.camera.modeTitles[modelData]
                        // Photo is always there, as on the 6T.
                        subtitle: modelData === "Photo" ? qsTr("Always shown") : ""
                        selected: modesSettings.camera.stripModes.indexOf(modelData) >= 0 || modelData === "Photo"
                        enabled: modelData !== "Photo"
                        showDivider: index < modesSettings.camera.modeKeys.length - 1
                        onClicked: modesSettings.toggle(modelData)
                    }
                }
            }
        }
    }
}
