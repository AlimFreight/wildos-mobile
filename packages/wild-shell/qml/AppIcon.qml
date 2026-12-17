import QtQuick
import WildShell
import WildShell.Backend
import Wild.Ui as WUi

// An app icon in the look and shape from Settings > Wallpaper and style >
// Home, drawn from the Wild set in Wild.Ui (WUi.AppIcon). Our own apps'
// icons come as assets/icons/<key>.svg from Apps.icon(); a store app's
// icon is its own tile, cut to the shape; any other app's theme icon sits
// on an empty tile of the same look and shape.
//
// live (home and the app grid) lets the icons the build brief names move:
// the clock, the map's dot, Music while something plays, and the unread
// badge on Messages and Mail.
Item {
    id: icon
    property string source
    property real size: Theme.u(60)
    property bool shadow: true
    property bool live: false
    // The desktop id the unread badge counts notifications for.
    property string appKey: ""
    // Overrides for previews of a look or shape other than the chosen one.
    property string look: Style.homeLook
    property string shape: Style.homeShape
    // Tinted icons take the accent (build brief).
    property color tint: Theme.accent

    readonly property string key: {
        const m = /\/assets\/icons\/([a-z]+)\.svg$/.exec(source)
        return m ? m[1] : ""
    }
    readonly property int unread: live && (key === "messages" || key === "mail") && appKey !== ""
                                  ? (Notifications.count, Notifications.countFor(Apps.desktopId(appKey))) : 0

    implicitWidth: size
    implicitHeight: size

    WUi.AppIcon {
        anchors.fill: parent
        size: icon.size
        key: icon.key
        // Assets we have no art for (voice, update) show as they are.
        source: icon.key === "" || !known ? icon.source : ""
        tiled: /[?&]tile$/.test(icon.source)
        look: icon.look
        shape: icon.shape
        tint: icon.tint
        shadow: icon.shadow
        // Nothing moves with the screen off: the clock hands and the map's
        // dot kept animating in the dark and cost battery and heat. Battery
        // saver stills them too.
        live: icon.live && Power.screenOn && !Theme.saver
        playing: icon.key === "music" && Media.playing
        badge: icon.unread
    }
}
