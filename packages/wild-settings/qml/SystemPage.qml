import QtQuick
import Wild.Ui
import WildSettings.Backend

// System: languages, keyboard, gestures, date and time, and reset.
Page {
    id: page
    title: qsTr("System")

    property string timeSummary: ""
    function readTime() {
        Sys.start("timedatectl", ["show", "-p", "Timezone", "-p", "NTP"], r => {
            const tz = (r.out.match(/Timezone=(.*)/) || [])[1] || ""
            const ntp = /NTP=yes/.test(r.out)
            page.timeSummary = (ntp ? qsTr("Automatic") : qsTr("Set by hand")) + (tz.length > 0 ? ", " + tz.replace(/_/g, " ") : "")
        })
    }
    Component.onCompleted: readTime()
    onVisibleChanged: if (visible) readTime()

    Gap { size: 16 }

    Group {
        GlyphRow {
            objectName: "system-language"
            glyph: "translate"
            title: qsTr("Languages")
            subtitle: Device.languageName
            onClicked: page.pageStack.push(Qt.resolvedUrl("LanguagePage.qml"))
        }
        GlyphRow {
            objectName: "system-keyboard"
            glyph: "keyboard"
            title: qsTr("Keyboard")
            subtitle: qsTr("Wild keyboard, autocorrect and suggestions")
            onClicked: page.pageStack.push(Qt.resolvedUrl("KeyboardPage.qml"))
        }
        GlyphRow {
            objectName: "system-gestures"
            glyph: "gesture"
            title: qsTr("Gestures")
            subtitle: qsTr("Swipe to go home and back, power button shortcuts")
            onClicked: page.pageStack.push(Qt.resolvedUrl("GesturesPage.qml"))
        }
        GlyphRow {
            objectName: "system-datetime"
            glyph: "clock"
            title: qsTr("Date and time")
            subtitle: page.timeSummary
            onClicked: page.pageStack.push(Qt.resolvedUrl("DateTimePage.qml"))
        }
    }

    Gap { size: 12 }

    Group {
        GlyphRow {
            objectName: "system-reset"
            glyph: "reset"
            title: qsTr("Reset options")
            subtitle: qsTr("Network, app preferences and settings")
            onClicked: page.pageStack.push(Qt.resolvedUrl("ResetPage.qml"))
        }
    }
}
