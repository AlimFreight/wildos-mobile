import QtQuick
import Wild.Ui
import WildSettings.Backend

// Reset options, as on Android. Each one undoes a set of choices and keeps
// the person's files. Erasing the phone needs the hardening layer's wipe
// of the encrypted disk, which does not exist yet, so it says so.
Page {
    id: page
    title: qsTr("Reset options")

    property string asking: ""
    property string done: ""

    readonly property var resets: ({
        network: {
            title: qsTr("Reset Wi-Fi, mobile and Bluetooth?"),
            body: qsTr("Saved Wi-Fi networks and their passwords, mobile data settings and paired Bluetooth devices are forgotten."),
            run: () => {
                Sys.start("sh", ["-c", "nmcli -t -f UUID,TYPE connection show | awk -F: '$2==\"802-11-wireless\"||$2==\"gsm\"||$2==\"bluetooth\"{print $1}' | xargs -r nmcli connection delete"], () => {})
                for (const d of Bluetooth.devices) if (d.paired) Bluetooth.forget(d.path)
            }
        },
        apps: {
            title: qsTr("Reset app preferences?"),
            body: qsTr("Default apps, notification switches and priority conversations go back to how they started. No app data is lost."),
            run: () => {
                Sys.removeFile(Sys.configDir() + "/mimeapps.list")
                Sys.removeFile(Sys.configDir() + "/wildos/notifications.conf")
            }
        },
        settings: {
            title: qsTr("Reset all settings?"),
            body: qsTr("Wallpaper, style, modes, keyboard, accessibility and the other settings go back to Wild OS's defaults. Your files, apps and accounts stay."),
            run: () => {
                for (const f of ["style", "shell", "modes", "keyboard", "notifications"])
                    Sys.removeFile(Sys.configDir() + "/wildos/" + f + ".conf")
                Sys.removeFile(Sys.configDir() + "/mimeapps.list")
                for (const k of [["org.gnome.desktop.interface", "enable-animations"], ["org.gnome.desktop.interface", "clock-format"],
                                 ["org.gnome.desktop.a11y.interface", "high-contrast"],
                                 ["org.gnome.desktop.a11y.applications", "screen-reader-enabled"],
                                 ["org.gnome.desktop.session", "idle-delay"]])
                    Sys.start("gsettings", ["reset", k[0], k[1]], () => {})
                Sys.start("systemctl", ["--user", "disable", "--now", "wild-modes.timer"], () => {})
            }
        }
    })

    Gap { size: 16 }

    Group {
        GlyphRow {
            objectName: "reset-network"
            icon: "wifi"
            title: qsTr("Reset Wi-Fi, mobile and Bluetooth")
            subtitle: page.done === "network" ? qsTr("Done") : ""
            onClicked: page.asking = "network"
        }
        GlyphRow {
            objectName: "reset-apps"
            icon: "apps"
            title: qsTr("Reset app preferences")
            subtitle: page.done === "apps" ? qsTr("Done") : ""
            onClicked: page.asking = "apps"
        }
        GlyphRow {
            objectName: "reset-settings"
            glyph: "reset"
            title: qsTr("Reset all settings")
            subtitle: page.done === "settings" ? qsTr("Done") : ""
            onClicked: page.asking = "settings"
        }
        GlyphRow {
            icon: "trash"
            title: qsTr("Erase everything")
            subtitle: qsTr("Not available yet. Wild OS cannot wipe the phone from Settings yet.")
            chevron: false
            interactive: false
            enabled: false
        }
    }

    Note { text: qsTr("Emergency contacts and medical information are kept by every reset here.") }

    overlay: [
        ConfirmSheet {
            open: page.asking.length > 0
            title: page.asking.length > 0 ? page.resets[page.asking].title : ""
            body: page.asking.length > 0 ? page.resets[page.asking].body : ""
            confirmText: qsTr("Reset")
            onConfirmed: {
                page.resets[page.asking].run()
                page.done = page.asking
                page.asking = ""
            }
            onCancelled: page.asking = ""
        }
    ]
}
