import QtQuick
import Wild.Ui

// Backups from other authenticator apps, found in Documents. The app sees
// no other folder, so the page says where to put the file.
Page {
    id: page
    title: qsTr("Bring codes over")

    property var files: auth.importableFiles()
    property string asking: ""
    property bool wrong: false
    property string result: ""
    property var skipped: []

    Connections {
        target: auth
        function onImportNeedsPassword(path, wrongPassword) {
            page.asking = path
            page.wrong = wrongPassword
        }
        function onImported(added, duplicates, skipped) {
            page.asking = ""
            let parts = []
            if (added === 0 && duplicates > 0) {
                parts.push(duplicates === 1 ? qsTr("You already had this account.") : qsTr("You already had all %1 of these accounts.").arg(duplicates))
            } else {
                parts.push(added === 1 ? qsTr("1 account added.") : qsTr("%1 accounts added.").arg(added))
                if (duplicates > 0) parts.push(duplicates === 1 ? qsTr("1 you already had was left as it was.") : qsTr("%1 you already had were left as they were.").arg(duplicates))
            }
            if (skipped.length > 0) parts.push(qsTr("%n could not be read.", "", skipped.length))
            page.result = parts.join(" ")
            page.skipped = skipped
        }
    }

    Gap { size: 8 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("Export your codes from the other app, put the file in Documents on this phone, and pick it here. Encrypted backups ask for the password you set when you made them.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 16 }

    Banner {
        visible: page.result.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        tone: "protected"
        title: qsTr("Done")
        body: page.result + (page.skipped.length > 0 ? "\n" + page.skipped.join("\n") : "")
    }

    Gap { size: page.result.length > 0 ? 12 : 0 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        visible: auth.error.length > 0
        text: auth.error
        size: 14
        color: Theme.textDestructive
        wrapMode: Text.WordWrap
    }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("In Documents")
    }

    Gap { size: 10 }

    ListGroup {
        visible: page.files.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        Repeater {
            model: page.files
            ListRow {
                required property var modelData
                icon: modelData.password ? "lock" : "folder"
                iconStyle: "circle"
                minHeight: 66
                title: modelData.name
                subtitle: modelData.kind + ", " + modelData.when
                onClicked: {
                    page.result = ""
                    auth.importFile(modelData.path, "")
                }
            }
        }
    }

    Label {
        visible: page.files.length === 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: auth.documentsAvailable ? qsTr("No backups from Aegis, andOTP or 2FAS are in Documents yet.")
                                      : qsTr("Authenticator cannot reach Documents on this phone.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Gap { size: 12 }

    Button {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.pageMargin)
        size: "medium"
        style: "secondary"
        text: qsTr("Look again")
        onClicked: page.files = auth.importableFiles()
    }

    Gap { size: 20 }

    SectionHeader {
        anchors.left: parent.left
        anchors.leftMargin: Theme.u(Theme.sectionInset)
        text: qsTr("From Google Authenticator")
    }

    Gap { size: 6 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(Theme.sectionInset)
        text: qsTr("In Google Authenticator, choose Transfer accounts, then Export. Scan each code it shows with Camera, tap Copy, and paste it on the Add an account page.")
        size: 15
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    overlay: PasswordSheet {
        open: page.asking.length > 0
        fileName: page.asking.split("/").pop()
        wrong: page.wrong
        busy: auth.busy
        onSubmitted: (password) => auth.importFile(page.asking, password)
        onCancelled: page.asking = ""
    }
}
