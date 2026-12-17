import QtQuick
import Wild.Ui
import WildContacts.Backend

// Bringing people over from a .vcf file: one handed to Contacts (opened
// from Files or a download), or any found in Downloads and Documents.
// Importing the same file twice updates those people rather than doubling
// them.
Page {
    id: page
    property var app
    property string offered
    property var files: []
    property string result
    title: qsTr("Import contacts")
    headerStyle: "title"

    function run(path, name) {
        const n = Pim.importFile(path)
        result = n < 0 ? qsTr("%1 could not be read.").arg(name)
               : n === 0 ? qsTr("There were no contacts in %1.").arg(name)
               : n === 1 ? qsTr("Added 1 contact from %1.").arg(name)
               : qsTr("Added %1 contacts from %2.").arg(n).arg(name)
    }

    Component.onCompleted: files = Pim.vcfFiles()

    Gap { size: 12 }
    Banner {
        visible: page.result.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        tone: page.result.indexOf("Added") === 0 ? "protected" : "attention"
        title: page.result
        body: ""
    }
    Gap { size: page.result.length > 0 ? 14 : 0 }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        text: qsTr("Export your contacts as a .vcf file from your old phone or from the web (Google Contacts, iCloud, Outlook), put it in Downloads, then tap it here.")
        size: 15
        color: Theme.textSecondary
    }
    Gap { size: 16 }

    ListGroup {
        visible: page.files.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        Repeater {
            model: page.files
            ListRow {
                required property var modelData
                icon: "download"
                iconStyle: "plain"
                titleWeight: 400
                minHeight: 64
                title: modelData.name
                subtitle: qsTr("%1, %2").arg(modelData.folder).arg(Qt.locale().toString(new Date(modelData.when), "d MMM, HH:mm"))
                chevron: false
                onClicked: page.run(modelData.path, modelData.name)
            }
        }
    }
    Label {
        visible: page.files.length === 0
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("No .vcf files in Downloads or Documents")
        size: 16
        weight: 500
    }

    overlay: ConfirmSheet {
        open: page.offered.length > 0
        destructive: false
        title: qsTr("Import contacts from %1?").arg(page.offered.split("/").pop())
        body: qsTr("People already on the phone from this file are updated, not added twice.")
        confirmText: qsTr("Import")
        cancelText: qsTr("Not now")
        onConfirmed: {
            const p = page.offered
            page.offered = ""
            page.run(p, p.split("/").pop())
        }
        onCancelled: page.offered = ""
    }
}
