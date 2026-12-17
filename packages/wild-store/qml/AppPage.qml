import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// An app's page ("App page" board): back, icon, name, summary and developer
// mark, the Install button, three trust tiles, screenshots, and "What it
// can use" from the app's Flatpak permissions. Below the board's end: the
// description and the facts (developer, licence, size, source).
Item {
    id: root
    property string appId
    readonly property var app: { Store.revision; return Store.app(appId) }
    readonly property bool found: !!app.id

    function back() { Window.window.pop() }
    Component.onCompleted: Store.loadDetails(appId)
    Connections {
        target: Store
        // Once the catalogue arrives (opened with --open before it loaded).
        function onChanged() { if (root.found && !root.app.detailsLoaded && !root.app.detailsPending && !root.app.detailsError) Store.loadDetails(root.appId) }
    }

    function sizeText(bytes) { return Format.size(bytes) }

    Page {
        id: page
        anchors.fill: parent
        headerStyle: "none"
        background: Theme.bgApp
        bottomPadding: 24

        // Back: 14 below the status row, 16 in.
        Item {
            width: parent.width
            height: Theme.u(14 + 44)
            RoundButton {
                x: Theme.u(16)
                y: Theme.u(14)
                Accessible.name: qsTr("Back to Store")
                onClicked: root.back()
            }
        }

        // Icon, name, summary, developer.
        Item {
            width: parent.width
            height: Theme.u(10) + Math.max(Theme.u(84), titles.implicitHeight)
            AppIconImage {
                id: icon
                x: Theme.u(22)
                y: Theme.u(10) + (parent.height - Theme.u(10) - height) / 2
                size: 84
                source: root.app.icon || ""
                name: root.app.name || ""
                appId: root.app.id || ""
            }
            Column {
                id: titles
                anchors.left: icon.right
                anchors.leftMargin: Theme.u(16)
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(22)
                y: Theme.u(10) + (parent.height - Theme.u(10) - height) / 2
                spacing: Theme.u(4)
                Label {
                    width: parent.width
                    text: root.app.name || ""
                    size: 28
                    weight: 600
                    tracking: -0.015
                    lineHeightMode: Text.FixedHeight
                    lineHeight: Theme.fs(34)
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                Label {
                    width: parent.width
                    text: root.app.summary || ""
                    size: 15
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.78)
                    wrapMode: Text.WordWrap
                }
                // Who made it, as plain text; a verified developer is said
                // here once, with no badge. An app from a source the person
                // added names that source instead.
                readonly property bool fromAdded: !!root.app.inCatalog && !root.app.verified && !!root.app.remoteTitle
                Label {
                    width: parent.width
                    visible: !!root.app.developer || !!root.app.verified || titles.fromAdded
                    text: titles.fromAdded ? (root.app.developer ? qsTr("By %1, from %2").arg(root.app.developer).arg(root.app.remoteTitle)
                                                                 : qsTr("From %1").arg(root.app.remoteTitle))
                        : !root.app.developer ? qsTr("Verified developer")
                        : root.app.verified ? qsTr("By %1, a verified developer").arg(root.app.developer)
                        : qsTr("By %1").arg(root.app.developer)
                    size: 13
                    weight: 600
                    color: Theme.textSecondary
                    elide: Text.ElideRight
                }
            }
        }

        Item { width: 1; height: Theme.u(18) }
        InstallBar {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: implicitHeight
            app: root.app
            onUninstallAsked: confirm.open = true
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            visible: !!root.app.error
            topPadding: Theme.u(10)
            text: root.app.error || ""
            size: 14
            weight: 500
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
        }

        // Trust tiles.
        Item { width: 1; height: Theme.u(14) }
        Row {
            id: tiles
            x: Theme.u(16)
            width: parent.width - 2 * x
            spacing: Theme.u(8)
            readonly property real tileWidth: (width - 2 * spacing) / 3
            readonly property real tileHeight: Math.max(phoneTile.implicitHeight, testedTile.implicitHeight, sourceTile.implicitHeight)
            TrustTile {
                id: phoneTile
                width: tiles.tileWidth
                height: tiles.tileHeight
                iconPath: StoreIcons.phone
                earned: !!root.app.phoneReady
                title: earned ? qsTr("Made for phones") : qsTr("Not made for phones")
                body: earned ? qsTr("Fits your screen") : qsTr("May not fit your screen")
            }
            TrustTile {
                id: testedTile
                width: tiles.tileWidth
                height: tiles.tileHeight
                shield: true
                earned: !!root.app.tested
                title: earned ? qsTr("Tested on Wild OS") : qsTr("Not tested yet")
                body: earned ? qsTr("Checked by our team") : qsTr("Not checked by our team")
            }
            TrustTile {
                id: sourceTile
                width: tiles.tileWidth
                height: tiles.tileHeight
                iconPath: StoreIcons.code
                earned: !!root.app.source
                title: earned ? qsTr("Built from source") : qsTr("Source not reviewed")
                body: !earned ? qsTr("Built by its developer") : root.app.reproducible ? qsTr("Code matches app") : qsTr("Built by Wild OS")
            }
        }

        // Screenshots.
        Item { width: 1; height: Theme.u(16); visible: strip.visible }
        ScreenshotStrip {
            id: strip
            width: parent.width
            height: implicitHeight
            visible: shots.length > 0
            shots: root.app.screenshots || []
            onOpened: (index) => viewer.show(index)
        }

        // What it can use.
        Item { width: 1; height: Theme.u(16) }
        Rectangle {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: uses.implicitHeight + 2 * Theme.u(8)
            radius: Theme.u(14)
            color: Theme.card

            Column {
                id: uses
                x: Theme.u(16)
                y: Theme.u(8)
                width: parent.width - 2 * x
                Label {
                    topPadding: Theme.u(4)
                    bottomPadding: Theme.u(2)
                    text: qsTr("What it can use")
                    size: 16
                    weight: 600
                    Accessible.role: Accessible.Heading
                }
                Repeater {
                    model: root.app.permissions || []
                    delegate: PermissionRow {
                        required property var modelData
                        width: uses.width
                        height: implicitHeight
                        permission: modelData
                    }
                }
                Label {
                    width: parent.width
                    visible: !root.app.detailsLoaded
                    topPadding: Theme.u(10)
                    bottomPadding: Theme.u(12)
                    text: root.app.detailsPending ? qsTr("Reading its permissions")
                        : root.app.detailsError ? qsTr("Its permissions could not be read. %1").arg(root.app.detailsError)
                        : ""
                    size: 14
                    color: Theme.textSecondary
                    wrapMode: Text.WordWrap
                }
            }
        }

        // About: description and facts.
        Item { width: 1; height: Theme.u(16); visible: about.visible }
        Rectangle {
            id: about
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: aboutColumn.implicitHeight + 2 * Theme.u(16)
            visible: root.found
            radius: Theme.u(14)
            color: Theme.card
            property bool expanded: false

            Column {
                id: aboutColumn
                x: Theme.u(16)
                y: Theme.u(16)
                width: parent.width - 2 * x
                spacing: Theme.u(10)
                Label {
                    text: qsTr("About %1").arg(root.app.name || "")
                    size: 16
                    weight: 600
                    width: parent.width
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                Label {
                    id: description
                    width: parent.width
                    visible: text.length > 0
                    text: (root.app.description || []).join("\n\n")
                    size: 15
                    color: Theme.textCardBody
                    wrapMode: Text.WordWrap
                    maximumLineCount: about.expanded ? 400 : 5
                    elide: Text.ElideRight
                }
                Label {
                    visible: description.truncated || about.expanded
                    text: about.expanded ? qsTr("Less") : qsTr("More")
                    size: 15
                    weight: 600
                    color: Theme.textTrust
                    Pressable {
                        anchors.fill: parent
                        anchors.margins: -Theme.u(12)
                        feedback: false
                        onClicked: about.expanded = !about.expanded
                    }
                }
                Rectangle { width: parent.width; height: 1; color: Theme.divider }
                Repeater {
                    model: [
                        [qsTr("Developer"), root.app.developer || ""],
                        [qsTr("Licence"), root.app.license || ""],
                        [qsTr("Download"), root.app.installed ? "" : root.sizeText(root.app.downloadSize)],
                        [qsTr("On this phone"), root.sizeText(root.app.installedSize)],
                        [qsTr("Its data"), root.app.installed ? root.sizeText(root.app.dataSize) : ""],
                        [qsTr("Version"), root.app.version || ""],
                        [qsTr("From"), root.app.remoteTitle || ""],
                        [qsTr("Tested"), root.app.testedOn ? Qt.formatDate(new Date(root.app.testedOn), "d MMMM yyyy") : ""],
                        // The exact source of this version, beside its bundle.
                        [qsTr("Source code"), root.app.sourceUrl ? qsTr("Download, %1").arg(root.sizeText(root.app.sourceSize)) : "", root.app.sourceUrl || ""]
                    ].filter(f => f[1].length > 0)
                    delegate: Item {
                        required property var modelData
                        width: aboutColumn.width
                        height: Math.max(Theme.u(24), value.implicitHeight)
                        Label {
                            text: modelData[0]
                            size: 15
                            color: Theme.textSecondary
                        }
                        Label {
                            id: value
                            anchors.right: parent.right
                            width: parent.width * 0.62
                            horizontalAlignment: Text.AlignRight
                            text: modelData[1]
                            color: modelData[2] ? Theme.textTrust : Theme.textPrimary
                            Pressable {
                                anchors.fill: parent
                                anchors.margins: -Theme.u(10)
                                visible: !!modelData[2]
                                feedback: false
                                Accessible.name: qsTr("Download the source code")
                                onClicked: Qt.openUrlExternally(modelData[2])
                            }
                            size: 15
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // Not in any catalogue and not installed.
        StatePanel {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: implicitHeight
            visible: !root.found && Store.status === "ready"
            icon: "info"
            title: qsTr("This app is not in the Store")
            body: qsTr("It may have been removed, or it is not made for phones.")
        }
    }

    ScreenshotViewer {
        id: viewer
        anchors.fill: parent
        shots: root.app.screenshots || []
    }

    // Uninstall: a sheet that says what happens to the app's data.
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: confirm.open ? 0.5 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.sheetFadeMs } }
        MouseArea { anchors.fill: parent; onClicked: confirm.open = false }
    }
    Sheet {
        id: confirm
        open: false
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Theme.u(260) + Theme.bottomInset
        onClosed: open = false

        Label {
            width: parent.width
            text: qsTr("Uninstall %1?").arg(root.app.name || "")
            size: 20
            weight: 600
            wrapMode: Text.WordWrap
        }
        Label {
            width: parent.width
            text: qsTr("Its settings and files stay on this phone, so they are back if you install it again.")
            size: 15
            color: Theme.textCardBody
            wrapMode: Text.WordWrap
        }
        Button {
            width: parent.width
            text: qsTr("Uninstall")
            style: "destructive"
            onClicked: {
                confirm.open = false
                Store.uninstall(root.appId)
            }
        }
        Button {
            width: parent.width
            text: qsTr("Keep app")
            style: "secondary"
            onClicked: confirm.open = false
        }
    }
}
