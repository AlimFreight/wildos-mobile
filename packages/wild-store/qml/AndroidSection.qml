import QtQuick
import QtQuick.Window
import Wild.Ui
import WildStore
import WildStore.Backend

// "Android apps" on Discover (docs/android-apps.md): Android itself, then
// F-Droid and Aurora Store, laid out as AppRow lays out an app. The two
// stores stay greyed with "Needs Android apps" until Android is on the
// phone, then each is one tap.
Column {
    id: section
    readonly property string androidState: { Android.revision; return Android.state }
    readonly property bool ready: androidState === "ready"

    function openPage() { Window.window.push(Qt.resolvedUrl("AndroidPage.qml")) }

    Item {
        width: parent.width
        height: Theme.u(28) + heading.height + Theme.u(4)
        Label {
            id: heading
            x: Theme.u(22)
            y: Theme.u(28)
            text: qsTr("Android apps")
            size: 20
            weight: 600
            Accessible.role: Accessible.Heading
        }
    }

    // Android itself.
    AndroidRowBase {
        x: Theme.u(18)
        width: section.width - 2 * x
        name: qsTr("Android apps")
        line: {
            Android.revision
            switch (section.androidState) {
            case "unavailable": return qsTr("Not on this version of Wild OS yet")
            case "installing":
            case "removing": return Android.detail
            case "ready": return qsTr("Ready. Get F-Droid or Aurora Store below.")
            case "absent":
                return Android.partialBytes > 0 && Android.downloadBytes > 0
                    ? qsTr("%1 of %2 downloaded. Get carries on from there.")
                        .arg(Format.size(Android.partialBytes)).arg(Format.size(Android.downloadBytes))
                    : qsTr("Runs apps made for Android. About 1.1 GB to download.")
            default: return qsTr("Runs apps made for Android")
            }
        }
        error: { Android.revision; return Android.error }
        buttonVisible: section.androidState !== "checking"
        buttonEnabled: section.androidState !== "unavailable"
        working: section.androidState === "installing" || section.androidState === "removing"
        stoppable: section.androidState === "installing"
        workText: section.androidState === "removing" ? qsTr("Removing") : qsTr("Installing")
        progress: { Android.revision; return Android.progress }
        installed: section.ready
        onTapped: section.openPage()
        onGetClicked: Android.install()
        onStopClicked: Android.cancel()
        onOpenClicked: section.openPage()
    }

    Repeater {
        model: ["fdroid", "aurora"]
        delegate: AndroidRowBase {
            required property string modelData
            readonly property var app: { Android.revision; return Android.app(modelData) }
            x: Theme.u(18)
            width: section.width - 2 * x
            name: app.name || ""
            icon: app.icon || ""
            dimmed: !section.ready && !app.job
            line: !section.ready ? qsTr("Needs Android apps") : app.job ? app.detail : app.summary
            error: app.error || ""
            buttonEnabled: section.ready
            working: !!app.job
            progress: app.progress === undefined ? -1 : app.progress
            installed: !!app.installed
            opens: true
            // Greyed, the row explains itself on Android apps' page.
            onTapped: section.openPage()
            onGetClicked: Android.getApp(modelData)
            onStopClicked: Android.cancelApp(modelData)
            onOpenClicked: Android.openApp(modelData)
        }
    }
}
