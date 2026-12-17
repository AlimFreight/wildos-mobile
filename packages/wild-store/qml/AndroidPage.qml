import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// Android apps' page, in the app page's layout: what it is, what it
// costs in space, Get with its progress, and Remove, which says first
// that every Android app and its data goes with it.
Item {
    id: root
    readonly property string androidState: { Android.revision; return Android.state }
    readonly property bool working: androidState === "installing" || androidState === "removing"

    function back() { Window.window.pop() }
    Component.onCompleted: Android.refresh()

    Page {
        id: page
        anchors.fill: parent
        headerStyle: "none"
        background: Theme.bgApp
        bottomPadding: 24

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

        Item {
            width: parent.width
            height: Theme.u(10) + Math.max(Theme.u(84), titles.implicitHeight)
            AndroidIcon {
                id: icon
                x: Theme.u(22)
                y: Theme.u(10) + (parent.height - Theme.u(10) - height) / 2
                size: 84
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
                    text: qsTr("Android apps")
                    size: 28
                    weight: 600
                    tracking: -0.015
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.Heading
                }
                Label {
                    width: parent.width
                    text: qsTr("Apps made for Android, each in its own window")
                    size: 15
                    color: Qt.rgba(232 / 255, 236 / 255, 248 / 255, 0.78)
                    wrapMode: Text.WordWrap
                }
            }
        }

        Item { width: 1; height: Theme.u(18) }

        // Not there: Get. Being set up or removed: what it is doing, and
        // Stop while it can stop. There: Remove.
        Item {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: Theme.u(56)

            Button {
                anchors.fill: parent
                visible: root.androidState === "absent" || root.androidState === "unavailable"
                cornerRadius: Theme.u(14)
                style: "primary"
                enabled: root.androidState === "absent"
                text: Android.error.length > 0 || Android.partialBytes > 0 ? qsTr("Carry on") : qsTr("Get Android apps")
                onClicked: Android.install()
            }
            Row {
                anchors.fill: parent
                spacing: Theme.u(10)
                visible: root.working
                Rectangle {
                    width: parent.width - (stop.visible ? stop.width + parent.spacing : 0)
                    height: parent.height
                    radius: Theme.u(14)
                    color: Theme.surface2
                    clip: true
                    Accessible.role: Accessible.ProgressBar
                    Accessible.name: Android.detail
                    Rectangle {
                        visible: Android.progress >= 0
                        height: parent.height
                        width: parent.width * Math.max(0, Android.progress)
                        radius: Theme.u(14)
                        color: Theme.accentSelected
                        Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
                    }
                    Label {
                        anchors.centerIn: parent
                        width: parent.width - Theme.u(24)
                        horizontalAlignment: Text.AlignHCenter
                        text: Android.detail
                        size: 15
                        weight: 600
                        elide: Text.ElideRight
                    }
                }
                RoundButton {
                    id: stop
                    visible: root.androidState === "installing"
                    size: 56
                    radius: Theme.u(14)
                    icon: "close"
                    iconSize: 20
                    Accessible.name: qsTr("Stop")
                    onClicked: Android.cancel()
                }
            }
            Button {
                anchors.fill: parent
                visible: root.androidState === "ready"
                cornerRadius: Theme.u(14)
                style: "destructive"
                text: qsTr("Remove Android apps")
                onClicked: confirm.open = true
            }
        }
        Label {
            x: Theme.u(22)
            width: parent.width - 2 * x
            visible: Android.error.length > 0
            topPadding: Theme.u(10)
            text: Android.error
            size: 14
            weight: 500
            color: Theme.textDestructive
            wrapMode: Text.WordWrap
        }

        Item { width: 1; height: Theme.u(16) }
        Rectangle {
            x: Theme.u(16)
            width: parent.width - 2 * x
            height: about.implicitHeight + 2 * Theme.u(16)
            radius: Theme.u(14)
            color: Theme.card

            Column {
                id: about
                x: Theme.u(16)
                y: Theme.u(16)
                width: parent.width - 2 * x
                spacing: Theme.u(10)
                Label {
                    text: qsTr("About Android apps")
                    size: 16
                    weight: 600
                    Accessible.role: Accessible.Heading
                }
                Label {
                    width: parent.width
                    text: root.androidState === "unavailable"
                        ? qsTr("This version of Wild OS does not have the parts Android needs yet. They come with a later update.")
                        : qsTr("Some apps will never be made for Wild OS. This runs them in Android, kept in a container of its own: LineageOS without any Google apps, from the Waydroid project.")
                    size: 15
                    color: Theme.textCardBody
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    text: qsTr("Nothing Android is on this phone until you get it. Android only runs while an Android app is open, and Remove takes it all away again, every Android app and its data with it.")
                    size: 15
                    color: Theme.textCardBody
                    wrapMode: Text.WordWrap
                }
                Label {
                    width: parent.width
                    text: qsTr("Once it is here, get F-Droid for free and open source apps, or Aurora Store for apps from Google Play without a Google account.")
                    size: 15
                    color: Theme.textCardBody
                    wrapMode: Text.WordWrap
                }
                Rectangle { width: parent.width; height: 1; color: Theme.divider }
                Repeater {
                    model: {
                        Android.revision
                        return [
                            [qsTr("Download"), root.androidState === "ready" ? ""
                                : Android.downloadBytes > 0 ? Format.size(Android.downloadBytes) : qsTr("About 1.1 GB")],
                            [qsTr("On this phone"), root.androidState === "ready" ? Format.size(Android.diskBytes) : ""],
                            [qsTr("From"), qsTr("Waydroid, LineageOS 20")]
                        ].filter(f => f[1].length > 0)
                    }
                    delegate: Item {
                        required property var modelData
                        width: about.width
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
                            size: 15
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }

    ConfirmSheet {
        id: confirm
        title: qsTr("Remove Android apps?")
        body: qsTr("Android, every Android app and all their data are deleted from this phone. You can get Android apps again later, but not what was in them.")
        confirmText: qsTr("Remove")
        cancelText: qsTr("Keep Android apps")
        onConfirmed: {
            confirm.open = false
            Android.remove()
        }
    }
}
