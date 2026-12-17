import QtQuick
import Wild.Ui

// The codes: a large title with Add and Settings beside it, search, and
// the accounts in one card, as the Settings board lists its rows.
Page {
    id: page
    title: qsTr("Codes")
    headerStyle: "large"

    property real now: Date.now() / 1000
    property string note: ""

    // Once a second, only while the app is in front: a frozen or hidden app
    // should not wake the phone (wildos-perfd freezes it 10 s later anyway).
    Timer {
        interval: 1000
        repeat: true
        triggeredOnStart: true
        running: Qt.application.state === Qt.ApplicationActive
        onTriggered: {
            page.now = Date.now() / 1000
            auth.tick()
        }
    }

    Timer {
        id: noteTimer
        interval: 2600
        onTriggered: page.note = ""
    }

    Connections {
        target: auth
        function onCopied(what) {
            page.note = qsTr("Code for %1 copied").arg(what)
            noteTimer.restart()
        }
        function onImported(added, duplicates, skipped) {
            page.note = added === 1 ? qsTr("Account added") : qsTr("%n accounts added", "", added)
            noteTimer.restart()
        }
    }

    Component.onCompleted: {
        Qt.inputMethod.hide()
        if (auth.pendingUri.length > 0) {
            pageStack.push(Qt.resolvedUrl("AddPage.qml"), { link: auth.pendingUri })
            auth.pendingUri = ""
        }
    }

    backdrop: Row {
        x: parent.width - width - Theme.u(Theme.pageMargin)
        y: Theme.topInset + Theme.u(28)
        spacing: Theme.u(8)
        RoundButton {
            icon: "plus"
            Accessible.name: qsTr("Add an account")
            onClicked: page.pageStack.push(Qt.resolvedUrl("AddPage.qml"))
        }
        // RoundButton draws only Icons names; the cog is Settings' glyph.
        Rectangle {
            width: Theme.u(44)
            height: width
            radius: width / 2
            color: Theme.surface2
            border.color: Theme.border
            border.width: 1
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Settings")
            Icon {
                anchors.centerIn: parent
                size: 22
                path: "M15 12a3 3 0 1 1-6 0a3 3 0 1 1 6 0M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"
            }
            Pressable {
                anchors.fill: parent
                radius: width / 2
                onClicked: page.pageStack.push(Qt.resolvedUrl("SettingsPage.qml"))
            }
        }
    }

    Gap { size: 16 }

    SearchField {
        visible: auth.total > 4
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        placeholder: qsTr("Search accounts")
        onTextChanged: auth.accounts.filter = text
    }

    Gap { size: auth.total > 4 ? 12 : 0 }

    ListGroup {
        visible: auth.accounts.count > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)

        Repeater {
            model: auth.accounts
            CodeRow {
                id: row
                uuid: model.uuid
                issuer: model.issuer
                name: model.name
                type: model.type
                code: model.code
                period: model.period
                now: page.now
                onCopy: auth.copyCode(row.uuid)
                onNext: auth.nextHotp(row.uuid)
                onOpen: page.pageStack.push(Qt.resolvedUrl("AccountPage.qml"), { uuid: row.uuid })
            }
        }
    }

    Label {
        visible: auth.total > 0 && auth.accounts.count === 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("No account matches.")
        size: 15
        color: Theme.textSecondary
    }

    Column {
        visible: auth.total === 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        spacing: Theme.u(12)

        Banner {
            width: parent.width
            title: qsTr("No accounts yet")
            body: qsTr("When a site offers an authenticator app for two-step sign-in, add it here. Your codes never leave this phone.")
            tone: "info"
        }
        Button {
            width: parent.width
            text: qsTr("Add an account")
            onClicked: page.pageStack.push(Qt.resolvedUrl("AddPage.qml"))
        }
        Button {
            width: parent.width
            text: qsTr("Bring codes from another app")
            style: "secondary"
            onClicked: page.pageStack.push(Qt.resolvedUrl("ImportPage.qml"))
        }
    }

    Gap { size: 16 }

    Label {
        visible: auth.total > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Tap a code to copy it. Touch and hold to rename or remove an account.")
        size: 13
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    overlay: Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(36) + Theme.bottomInset
        width: noteLabel.width + Theme.u(32)
        height: Theme.u(44)
        radius: Theme.u(Theme.radiusControl)
        color: Theme.surface3
        border.color: Theme.border
        opacity: page.note.length > 0 ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Label {
            id: noteLabel
            anchors.centerIn: parent
            text: page.note
            size: 15
            weight: 500
        }
    }
}
