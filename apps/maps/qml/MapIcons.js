.pragma library

// Line icons Maps needs beyond Wild.Ui's set, drawn on the same 24 unit
// grid with round caps so they sit beside the system ones.

var navigate = "M3 11 21 3 13 21 11 13Z"
var more = "M5 12h.01M12 12h.01M19 12h.01"
var star = "M12 3l2.8 5.7 6.2.9-4.5 4.4 1.1 6.2L12 17.3l-5.6 2.9 1.1-6.2L3 9.6l6.2-.9z"
var directions = "M21.4 11.3 12.7 2.6a1 1 0 0 0-1.4 0L2.6 11.3a1 1 0 0 0 0 1.4l8.7 8.7a1 1 0 0 0 1.4 0l8.7-8.7a1 1 0 0 0 0-1.4zM9 14v-2a2 2 0 0 1 2-2h5M14 8l2 2-2 2"
var share = "M4 12v7a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-7M16 6l-4-4-4 4M12 2v13"
var clock = "M12 7v5l3 2M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18z"
var pin = "M12 21s-7-6.1-7-11.5a7 7 0 0 1 14 0C19 14.9 12 21 12 21zM12 12a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5z"
var copy = "M11 9h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2h-8a2 2 0 0 1-2-2v-8a2 2 0 0 1 2-2zM5 15V5a2 2 0 0 1 2-2h10"
var map = "M9 4 3 6v14l6-2 6 2 6-2V4l-6 2-6-2zM9 4v14M15 6v14"
var food = "M7 3v8M4 3v5a3 3 0 0 0 6 0V3M7 11v10M17 21V3c-2 1-3 4-3 8h3"
var coffee = "M4 9h13v5a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5V9zM17 10h1.5a2.5 2.5 0 0 1 0 5H17M8 3v3M12 3v3"
var fuel = "M4 21V5a2 2 0 0 1 2-2h6a2 2 0 0 1 2 2v16M3 21h12M4 11h10M14 8l3 3v6a1.5 1.5 0 0 0 3 0V9l-3-3"
var parking = "M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM9 17V7h4a3 3 0 0 1 0 6H9"
var shop = "M5 8h14l-1 12H6L5 8zM9 8V6a3 3 0 0 1 6 0v2"
var flag = "M5 21V4h11l-2 4 2 4H5"

var turns = {
    straight: "M12 20V4M6 10l6-6 6 6",
    right: "M6 20v-7a4 4 0 0 1 4-4h9M15 5l4 4-4 4",
    left: "M18 20v-7a4 4 0 0 0-4-4H5M9 5 5 9l4 4",
    slightRight: "M8 20v-7l8-8M10 5h6v6",
    slightLeft: "M16 20v-7L8 5M14 5H8v6",
    sharpRight: "M7 4v8l10 6M11 19h6v-6",
    sharpLeft: "M17 4v8L7 18M13 19H7v-6",
    uturnLeft: "M17 20V9a5 5 0 0 0-10 0v6M3 11l4 4 4-4",
    uturnRight: "M7 20V9a5 5 0 0 1 10 0v6M21 11l-4 4-4-4",
    roundabout: "M12 21v-6M9 9.5A4 4 0 1 1 12 15M9 9.5 5 6M5 10V6h4",
    exitLeft: "M16 20v-7L8 5M14 5H8v6",
    exitRight: "M8 20v-7l8-8M10 5h6v6",
    arrive: flag
}
