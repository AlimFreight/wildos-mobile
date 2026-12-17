import QtQuick
import QtQuick.Shapes

// A picture cropped to fill a rounded rectangle (thumbnails, album covers,
// the camera's last photo). Drawn as a shape filled with the picture, so
// the corners are smooth without a shader effect.
Item {
    id: rounded
    property alias source: picture.source
    property alias sourceSize: picture.sourceSize
    property alias fillMode: picture.fillMode
    property alias status: picture.status
    property real radius: 0

    Image {
        id: picture
        width: rounded.width
        height: rounded.height
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
    }

    ShaderEffectSource {
        id: texture
        width: rounded.width
        height: rounded.height
        sourceItem: picture
        hideSource: true
        visible: false
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            strokeWidth: 0
            fillItem: texture
            PathRectangle {
                width: rounded.width
                height: rounded.height
                radius: Math.min(rounded.radius, rounded.width / 2, rounded.height / 2)
            }
        }
    }
}
