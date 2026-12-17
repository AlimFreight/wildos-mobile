import QtQuick
import Wild.Ui
import WildPhotos.Backend

// Search by month, weekday, year, album or file name. Nothing leaves the
// phone: this filters the library in memory.
Item {
    id: view
    property var home
    property bool active: false
    readonly property var photos: results.visible ? results.photos : []

    onActiveChanged: if (!active) field.input.focus = false

    LargeHeader {
        id: header
        width: parent.width
        title: qsTr("Search")
    }

    SearchField {
        id: field
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.u(16)
        anchors.top: header.bottom
        anchors.topMargin: Theme.u(4)
        placeholder: qsTr("Months, days or albums")
    }

    PhotoGridView {
        id: results
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(10)
        anchors.bottom: parent.bottom
        home: view.home
        query: field.text
        visible: field.text.trim().length > 0
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: field.bottom
        anchors.topMargin: Theme.u(48)
        width: parent.width - Theme.u(80)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        visible: field.text.trim().length === 0 || results.count === 0
        text: field.text.trim().length === 0
            ? qsTr("Try a month, a day such as Wednesday, or an album such as Camera.")
            : qsTr("Nothing matches %1.").arg(field.text.trim())
        size: 15
        color: Theme.textSecondary
    }
}
