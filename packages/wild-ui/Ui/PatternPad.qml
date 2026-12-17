import QtQuick
import QtQuick.Shapes

// The pattern lock: nine points in a 3 x 3 grid. A finger drawn through four
// or more of them gives their numbers, 1 to 9 row by row, as the secret, the
// same digits the start-up unlock screen (wild-unlock) makes from a pattern.
Item {
    id: pad

    property color dotColour: "#ffffff"
    property color lineColour: "#8faaff"
    property bool busy: false
    // Hidden while it is drawn (Settings > Security > Make pattern visible
    // off): the points still light, the line is not drawn.
    property bool showLine: true
    property string pin: ""
    signal submitted(string pin)
    // Fewer than four points: too short to be a pattern.
    signal tooShort()
    signal pointAdded()

    readonly property real step: width / 3
    readonly property real hitRadius: step * 0.36
    property var points: []
    property point finger: Qt.point(-1, -1)

    implicitWidth: 282
    implicitHeight: width

    function clear() { pin = ""; points = []; finger = Qt.point(-1, -1) }
    function shake() { shakeAnim.restart(); clear() }
    function accept() {}
    function centre(i) { return Qt.point(step / 2 + (i % 3) * step, step / 2 + Math.floor(i / 3) * step) }

    function hit(x, y) {
        for (let i = 0; i < 9; i++) {
            const c = centre(i)
            if (points.indexOf(i) < 0 && (x - c.x) * (x - c.x) + (y - c.y) * (y - c.y) <= hitRadius * hitRadius) {
                // Passing straight over a point between two others takes it
                // too, as every pattern lock does.
                if (points.length > 0) {
                    const last = points[points.length - 1]
                    const mid = (last + i) / 2
                    if (Number.isInteger(mid) && (last % 3 + i % 3) % 2 === 0
                            && (Math.floor(last / 3) + Math.floor(i / 3)) % 2 === 0 && points.indexOf(mid) < 0)
                        points.push(mid)
                }
                points.push(i)
                points = points.slice()
                pad.pointAdded()
            }
        }
    }

    Item {
        id: body
        width: pad.width
        height: pad.height

        Shape {
            anchors.fill: parent
            visible: pad.showLine && pad.points.length > 0
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: pad.lineColour
                strokeWidth: Math.max(3, pad.step * 0.04)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathPolyline {
                    path: {
                        const out = pad.points.map(i => pad.centre(i))
                        if (pad.finger.x >= 0 && pad.points.length > 0) out.push(pad.finger)
                        return out
                    }
                }
            }
        }

        Repeater {
            model: 9
            Rectangle {
                required property int index
                readonly property bool on: pad.points.indexOf(index) >= 0
                readonly property point c: pad.centre(index)
                width: on ? pad.step * 0.2 : pad.step * 0.14
                height: width
                radius: width / 2
                x: c.x - width / 2
                y: c.y - height / 2
                color: on ? pad.lineColour : pad.dotColour
                opacity: on ? 1 : 0.55
                Behavior on width { enabled: !Theme.reducedMotion; SpringAnimation { spring: Theme.qtSoft.spring; damping: Theme.qtSoft.damping; epsilon: 0.25 } }
            }
        }
    }

    MultiPointTouchArea {
        anchors.fill: parent
        enabled: !pad.busy
        maximumTouchPoints: 1
        mouseEnabled: true
        onPressed: (touches) => { pad.clear(); pad.hit(touches[0].x, touches[0].y); pad.finger = Qt.point(touches[0].x, touches[0].y) }
        onUpdated: (touches) => { pad.hit(touches[0].x, touches[0].y); pad.finger = Qt.point(touches[0].x, touches[0].y) }
        onReleased: {
            pad.finger = Qt.point(-1, -1)
            if (pad.points.length >= 4) {
                pad.pin = pad.points.map(i => String(i + 1)).join("")
                pad.submitted(pad.pin)
            } else {
                const any = pad.points.length > 0
                pad.clear()
                if (any) pad.tooShort()
            }
        }
    }

    SequentialAnimation {
        id: shakeAnim
        NumberAnimation { target: body; property: "x"; to: 10; duration: 50 }
        NumberAnimation { target: body; property: "x"; to: -8; duration: 75 }
        NumberAnimation { target: body; property: "x"; to: 6; duration: 75 }
        NumberAnimation { target: body; property: "x"; to: 0; duration: 85 }
    }
}
