import QtQuick
import Wild.Ui
import "MapIcons.js" as MapIcons

// The next manoeuvre as a bold arrow.
Icon {
    property string turn: "straight"
    path: MapIcons.turns[turn] || MapIcons.turns.straight
    }
