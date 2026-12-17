// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtWebEngine
import Wild.Ui
import WildBrowser

// Downloads this session, saved in the Downloads folder.
Page {
    id: page
    title: qsTr("Downloads")

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 14
        text: qsTr("Saved in your Downloads folder. This list shows what was downloaded since Browser opened.")
    }
    Gap { size: 14 }

    ListGroup {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(16)
        anchors.rightMargin: Theme.u(16)
        visible: list.count > 0
        Repeater {
            id: list
            model: Downloads
            delegate: ListRow {
                required property int index
                required property string fileName
                required property int downloadState
                required property var received
                required property var total
                readonly property bool running: downloadState === WebEngineDownloadRequest.DownloadInProgress
                title: fileName
                subtitle: running ? (total > 0 ? qsTr("%1 of %2").arg(Web.formatSize(received)).arg(Web.formatSize(total))
                                               : Web.formatSize(received))
                        : downloadState === WebEngineDownloadRequest.DownloadCompleted ? Web.formatSize(received)
                        : downloadState === WebEngineDownloadRequest.DownloadCancelled ? qsTr("Cancelled")
                        : qsTr("Did not finish")
                icon: "download"
                chevron: false
                interactive: false
                Item {
                    width: Theme.u(44)
                    height: Theme.u(44)
                    Icon { anchors.centerIn: parent; name: running ? "close" : "trash"; size: 18; color: Theme.textSecondary }
                    Pressable {
                        anchors.fill: parent
                        radius: width / 2
                        onClicked: running ? Downloads.cancel(index) : Downloads.remove(index)
                        Accessible.name: running ? qsTr("Cancel") : qsTr("Remove from list")
                    }
                }
                Rectangle {
                    parent: parent
                    visible: running && total > 0
                    anchors.bottom: parent.bottom
                    x: Theme.u(56)
                    height: Theme.u(2)
                    width: (parent.width - x) * (total > 0 ? received / total : 0)
                    color: Theme.accent
                }
            }
        }
    }

    Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.u(22)
        anchors.rightMargin: Theme.u(22)
        visible: list.count === 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: Theme.textSecondary
        size: 15
        text: qsTr("Files you download show up here.")
    }
}
