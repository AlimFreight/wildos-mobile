import QtQuick
import Wild.Ui
import Wild.Platform

AppWindow {
    id: win
    title: "Platform probe"
    property string result: ""

    property int fixes: 0
    Location {
        id: where
        onUpdated: (lat, lon, acc, speed, heading) => { win.fixes++; win.result = "fix " + win.fixes + ": " + lat.toFixed(5) + ", " + lon.toFixed(5) + " ±" + acc + " m" }
        onFailed: (error) => win.result = "location: " + error
    }
    Speech {
        id: voice
        onFailed: (error) => win.result = "speech: " + error
    }

    FilePicker {
        id: picker
        property string mode
        onPicked: (urls, names, kept) => {
            if (mode === "folder") win.result = "folder " + names[0] + " (kept: " + kept + "): " + probe.list(urls[0])
            else if (mode === "save") win.result = "save " + names[0] + ": " + probe.write(urls[0])
            else win.result = urls.length + " file(s): " + names.join(", ") + "; first " + probe.read(urls[0])
        }
        onFailed: (error) => win.result = "picker: " + error
    }

    initialPage: Component {
        Page {
            title: "Platform probe"
            Column {
                x: Theme.u(16)
                width: parent.width - 2 * x
                spacing: Theme.u(12)
                Label { width: parent.width; wrapMode: Text.WordWrap; size: 14; text: "home: " + probe.home() }
                Label {
                    width: parent.width; wrapMode: Text.WordWrap; size: 14
                    visible: shareDir.length > 0
                    text: "shared in: " + shareDir + ": " + probe.list("file://" + shareDir)
                }
                Button { width: parent.width; text: "Pick a file"; onClicked: { picker.mode = "open"; picker.open({ mode: "open" }) } }
                Button { width: parent.width; style: "secondary"; text: "Pick a folder"; onClicked: { picker.mode = "folder"; picker.open({ mode: "folder", keep: true }) } }
                Button { width: parent.width; style: "secondary"; text: "Save a file"; onClicked: { picker.mode = "save"; picker.open({ mode: "save", name: "probe.txt" }) } }
                Button {
                    width: parent.width; style: "secondary"
                    text: where.watching ? "Stop watching" : "Watch location"
                    onClicked: where.watching ? where.stop() : where.watch("It asked because you tapped Watch location.", 1000, "exact")
                }
                Button { width: parent.width; style: "secondary"; text: "Speak"; onClicked: voice.say("In two hundred metres, turn left.", "en-GB") }
                Label { width: parent.width; wrapMode: Text.WordWrap; size: 15; text: win.result }
            }
        }
    }
}
