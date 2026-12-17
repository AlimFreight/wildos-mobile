import QtQuick
import Wild.Ui

// A contact's photo in a circle, or their initial on Wild.Ui's gradient.
Item {
    id: person
    property string name
    property string photo
    property real size: 44

    implicitWidth: Theme.u(size)
    implicitHeight: Theme.u(size)

    Avatar {
        anchors.fill: parent
        visible: picture.status !== Image.Ready
        name: person.name
        size: person.size
    }
    RoundedImage {
        id: picture
        anchors.fill: parent
        radius: width / 2
        visible: status === Image.Ready
        source: person.photo.length > 0 ? "file://" + person.photo : ""
    }
}
