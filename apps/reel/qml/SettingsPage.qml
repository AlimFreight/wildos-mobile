import QtQuick
import Wild.Ui
import WildReel
import "Fmt.js" as Fmt

// Reel's settings, in the Settings app's grouped rows.
Page {
    id: page
    property var app
    title: qsTr("Settings")
    bottomPadding: 24 + app.playerReserve / Theme.u(1)

    SectionHeader { x: Theme.u(22); text: qsTr("Playing") }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("Highest picture quality")
        size: 14
        color: Theme.textSecondary
    }
    Gap { size: 8 }
    SegmentedControl {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        options: [[360, "360p"], [480, "480p"], [720, "720p"], [1080, "1080p"]]
        current: page.app.settings.quality
        onPicked: (v) => page.app.setting("quality", v)
    }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("Lower uses less data and battery. 1080p can stutter on older phones.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }
    Gap { size: 16 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Keep playing in the background")
            subtitle: qsTr("Sound carries on when you leave the app")
            chevron: false
            interactive: false
            Switch {
                checked: page.app.settings.background
                onToggled: (on) => page.app.setting("background", on)
            }
        }
    }

    Gap { size: 22 }
    SectionHeader { x: Theme.u(22); text: qsTr("SponsorBlock") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Skip sponsored segments")
            subtitle: qsTr("Uses sponsor.ajay.app, run by volunteers")
            chevron: false
            interactive: false
            Switch {
                checked: page.app.settings.sponsorBlock
                onToggled: (on) => page.app.setting("sponsorBlock", on)
            }
        }
        Repeater {
            model: [
                ["sponsor", qsTr("Paid sponsors")],
                ["selfpromo", qsTr("Self-promotion")],
                ["interaction", qsTr("Reminders to like and subscribe")],
                ["intro", qsTr("Intros")],
                ["outro", qsTr("End cards and credits")]
            ]
            delegate: ListRow {
                id: catRow
                required property var modelData
                visible: page.app.settings.sponsorBlock
                title: modelData[1]
                titleWeight: 400
                chevron: false
                interactive: false
                Switch {
                    checked: page.app.settings.sponsorCategories.indexOf(catRow.modelData[0]) >= 0
                    onToggled: (on) => {
                        const key = catRow.modelData[0]
                        const cats = page.app.settings.sponsorCategories.filter(c => c !== key)
                        if (on) cats.push(key)
                        page.app.setting("sponsorCategories", cats)
                    }
                }
            }
        }
    }
    Gap { size: 8 }
    Label {
        x: Theme.u(22)
        width: parent.width - 2 * x
        text: qsTr("When on, the app asks SponsorBlock for the first four characters of a scrambled video id, so it never learns which video you watch.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 22 }
    SectionHeader { x: Theme.u(22); text: qsTr("Privacy") }
    Gap { size: 8 }
    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        ListRow {
            title: qsTr("Keep watch history")
            chevron: false
            interactive: false
            Switch {
                checked: page.app.settings.keepHistory
                onToggled: (on) => page.app.setting("keepHistory", on)
            }
        }
        ListRow {
            title: qsTr("Clear history")
            titleColor: Theme.textDestructive
            chevron: false
            onClicked: { page.app.clearHistory(); page.app.toast(qsTr("History cleared")) }
        }
        ListRow {
            id: cacheRow
            property real used: Store.usage("cache")
            title: qsTr("Clear cache")
            value: Fmt.bytes(used)
            chevron: false
            onClicked: { Store.clearCache(); used = Store.usage("cache"); page.app.toast(qsTr("Cache cleared")) }
        }
    }

    Gap { size: 22 }
    NoteCard {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        text: qsTr("Reel talks to YouTube directly, without an account. YouTube sees your connection's address, as it would in a browser. Reel is not made or approved by YouTube or Google.")
    }
}
