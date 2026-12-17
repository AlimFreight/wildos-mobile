// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtWebEngine
import Wild.Ui
import WildBrowser

// Find in page, in the address bar's place: the field, "2 of 5", previous,
// next and close, the same 46 point field and 44 point round buttons.
Item {
    id: bar
    property var view: null
    signal done()

    implicitHeight: Theme.u(12 + 46 + 12 + 18)
    height: implicitHeight

    function start() {
        input.text = ""
        input.forceActiveFocus()
        Qt.inputMethod.show()
    }
    function finish() {
        if (view) {
            view.findText("")
        }
        input.focus = false
        Qt.inputMethod.hide()
        done()
    }
    onVisibleChanged: {
        if (visible) {
            start()
            BackHandlers.add(bar, () => { bar.finish() })
        } else {
            BackHandlers.remove(bar)
        }
    }
    Component.onDestruction: BackHandlers.remove(bar)

    Rectangle {
        anchors.fill: parent
        color: Theme.bgApp
        Rectangle { width: parent.width; height: 1; color: Theme.surface2 }
    }

    Row {
        x: Theme.u(16)
        y: Theme.u(12)
        width: parent.width - 2 * x
        spacing: Theme.u(10)

        Rectangle {
            width: parent.width - 3 * Theme.u(44 + 10)
            height: Theme.u(46)
            radius: Theme.u(Theme.radiusControl)
            color: Theme.surface1
            border.color: Theme.selection
            TextInput {
                id: input
                anchors.left: parent.left
                anchors.right: count.left
                anchors.leftMargin: Theme.u(18)
                anchors.rightMargin: Theme.u(8)
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.fontUi
                font.pixelSize: Theme.fs(17)
                color: Theme.textPrimary
                clip: true
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onTextChanged: if (bar.view) bar.view.findText(text)
                onAccepted: if (bar.view) bar.view.findText(text)
                TextSelection {}
                Label {
                    visible: input.text.length === 0
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Find in page")
                    color: Theme.textSecondary
                    size: 17
                }
            }
            Label {
                id: count
                anchors.right: parent.right
                anchors.rightMargin: Theme.u(14)
                anchors.verticalCenter: parent.verticalCenter
                visible: input.text.length > 0 && !!bar.view
                text: bar.view && bar.view.findCount > 0 ? qsTr("%1 of %2").arg(bar.view.findIndex).arg(bar.view.findCount)
                                                          : qsTr("None")
                color: Theme.textSecondary
                size: 14
            }
        }
        RoundButton {
            icon: "chevronDown"
            rotation: 180
            onClicked: if (bar.view) bar.view.findText(input.text, WebEngineView.FindBackward)
            Accessible.name: qsTr("Previous")
        }
        RoundButton {
            icon: "chevronDown"
            onClicked: if (bar.view) bar.view.findText(input.text)
            Accessible.name: qsTr("Next")
        }
        RoundButton {
            icon: "close"
            onClicked: bar.finish()
            Accessible.name: qsTr("Close find")
        }
    }
}
