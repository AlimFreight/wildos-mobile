import QtQuick
import Wild.Ui
import WildSettings.Backend

// Passwords and passkeys: the passwords apps saved in the phone's keyring
// (Secret Service, gnome-keyring) and the Wi-Fi passwords NetworkManager
// keeps. Names only here; a password shows after the PIN, on its page.
Page {
    id: page
    title: qsTr("Passwords and passkeys")

    property bool askPin: false
    Component.onCompleted: Secrets.refresh()
    onVisibleChanged: if (visible) Secrets.refresh()
    refreshable: true
    onRefresh: { Secrets.refresh(); refreshing = false }

    Gap { size: 16 }

    Group {
        GlyphRow {
            glyph: "key"
            icon: "key"
            title: Secrets.summary
            subtitle: qsTr("Kept in this phone's keyring. Wild OS does not copy them anywhere.")
            chevron: false
            interactive: false
        }
    }

    Gap { size: 12; visible: Secrets.available && !Secrets.keyringReady }

    Group {
        visible: Secrets.available && !Secrets.keyringReady
        GlyphRow {
            objectName: "passwords-open"
            icon: "lock"
            title: qsTr("Open the keyring")
            subtitle: qsTr("Enter your PIN so apps can save and use passwords. It stays open until the phone restarts.")
            onClicked: page.askPin = true
        }
    }

    Heading { text: qsTr("Saved by apps") }

    Group {
        visible: Secrets.items.length > 0
        Repeater {
            model: Secrets.items
            delegate: GlyphRow {
                required property var modelData
                glyph: "key"
                title: modelData.place
                subtitle: modelData.user.length > 0 ? modelData.user : modelData.label
                onClicked: page.pageStack.push(Qt.resolvedUrl("PasswordPage.qml"), { entry: modelData })
            }
        }
    }
    Note {
        visible: Secrets.items.length === 0
        gap: 4
        text: Secrets.available ? qsTr("No app has saved a password yet.")
                                : qsTr("The phone's keyring is not running, so apps cannot save passwords.")
    }

    Heading { text: qsTr("Wi-Fi networks") }

    Group {
        visible: Secrets.wifi.length > 0
        Repeater {
            model: Secrets.wifi
            delegate: ListRow {
                required property var modelData
                icon: "wifi"
                minHeight: 66
                title: modelData.ssid
                subtitle: modelData.security
                onClicked: page.pageStack.push(Qt.resolvedUrl("PasswordPage.qml"), {
                    entry: { path: modelData.path, place: modelData.ssid, user: "", label: modelData.ssid, wifi: true } })
            }
        }
    }
    Note {
        visible: Secrets.wifi.length === 0
        gap: 4
        text: qsTr("No Wi-Fi passwords saved.")
    }

    Heading { text: qsTr("Passkeys") }

    Group {
        GlyphRow {
            objectName: "passkeys-row"
            glyph: "key"
            title: qsTr("Not supported yet")
            subtitle: qsTr("Wild OS cannot make or keep passkeys on this phone yet. Sites that offer them still let you sign in with a password.")
            chevron: false
            interactive: false
        }
    }

    overlay: [
        PinSheet {
            open: page.askPin
            reason: qsTr("Enter your PIN to open the phone's keyring.")
            onClosed: page.askPin = false
            onUnlocked: page.askPin = false
        }
    ]
}
