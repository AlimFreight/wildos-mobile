pragma Singleton
import QtQuick

// Sunrise and sunset for a day at a place (NOAA's simple formula, to a
// minute or two), for Night Light's Sunset to sunrise. Null where the sun
// does not set or rise that day, or the place is unknown.
QtObject {
    function times(day, lat, lon) {
        if (isNaN(lat) || isNaN(lon)) return null
        const rad = Math.PI / 180
        const start = new Date(day.getFullYear(), 0, 0)
        const n = Math.floor((day - start) / 86400000)
        const g = 2 * Math.PI / 365 * (n - 1)
        const eqTime = 229.18 * (0.000075 + 0.001868 * Math.cos(g) - 0.032077 * Math.sin(g)
                                 - 0.014615 * Math.cos(2 * g) - 0.040849 * Math.sin(2 * g))
        const decl = 0.006918 - 0.399912 * Math.cos(g) + 0.070257 * Math.sin(g) - 0.006758 * Math.cos(2 * g)
                     + 0.000907 * Math.sin(2 * g) - 0.002697 * Math.cos(3 * g) + 0.00148 * Math.sin(3 * g)
        const cosH = Math.cos(90.833 * rad) / (Math.cos(lat * rad) * Math.cos(decl)) - Math.tan(lat * rad) * Math.tan(decl)
        if (cosH > 1 || cosH < -1) return null
        const ha = Math.acos(cosH) / rad
        // Minutes after midnight UTC.
        const riseUtc = 720 - 4 * (lon + ha) - eqTime
        const setUtc = 720 - 4 * (lon - ha) - eqTime
        const midnight = Date.UTC(day.getFullYear(), day.getMonth(), day.getDate())
        return { rise: new Date(midnight + riseUtc * 60000), set: new Date(midnight + setUtc * 60000) }
    }
}
