import QtQuick
import WildShell

// Small weather widget (Home board): temperature, the sun-and-cloud mark,
// summary and the day's range. Only shown when there is weather to show.
Card {
    id: card
    property var weather
    radius: Theme.radiusCard
    height: Theme.u(132)

    Text {
        x: Theme.u(16)
        y: Theme.u(14)
        text: card.weather ? card.weather.temp : ""
        color: Theme.textPrimary
        font.family: Theme.fontUi
        font.pixelSize: Theme.u(52)
        font.weight: Theme.weight(Font.ExtraLight)
        font.letterSpacing: -0.04 * Theme.u(52)
        lineHeight: Theme.u(52)
        lineHeightMode: Text.FixedHeight
    }

    Image {
        anchors.right: parent.right
        anchors.rightMargin: Theme.u(16)
        y: Theme.u(14)
        width: Theme.u(42)
        height: Theme.u(35)
        sourceSize: Qt.size(width * 2, height * 2)
        source: "data:image/svg+xml;base64," + Qt.btoa(
            '<svg xmlns="http://www.w3.org/2000/svg" width="48" height="40" viewBox="0 0 48 40"><defs><linearGradient id="s" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#ffe08a"/><stop offset="1" stop-color="#ff8a5c"/></linearGradient></defs>'
            + '<circle cx="30" cy="14" r="11" fill="url(#s)"/><path d="M12 36 h22 a8 8 0 0 0 0-16 a10 10 0 0 0-19 3 a6.5 6.5 0 0 0-3 13 z" fill="' + (Theme.dark ? "#ffffff" : "#c3c9d4") + '" fill-opacity="0.92"/></svg>')
    }

    Column {
        x: Theme.u(16)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.u(14)
        spacing: Theme.u(1)
        Text {
            text: card.weather ? card.weather.summary : ""
            color: Theme.textPrimary
            font.family: Theme.fontUi
            font.pixelSize: Theme.u(15)
            font.weight: Theme.weight(Font.DemiBold)
        }
        Text {
            text: card.weather ? card.weather.range : ""
            color: Theme.textPrimary
            opacity: 0.78
            font.family: Theme.fontUi
            font.weight: Theme.weight(Font.Normal)
            font.pixelSize: Theme.u(13)
        }
    }
}
