.pragma library

// The Settings tree from the "Settings: every menu" board (D.P in its
// script): every page as rows. nav [label, value, page], link [label,
// value, screen], tog [label, key, default], val [label, value], rad
// [group, label, default], sld [label, key, default], hdr [title],
// btn [label, danger], meter [label, percent, text]. TreeStore binds the
// keys to the system; the values here are the board's defaults.

var roots = ["net", "devices", "apps", "notif", "battery", "storage", "sound", "display", "wallpaper", "a11y", "security", "location", "safety", "accounts", "modes", "desktop", "system", "about"];

var pages = {
 "net": {
  "title": "Network and internet",
  "rows": [
   [
    "nav",
    "Internet",
    "Home",
    "internet"
   ],
   [
    "nav",
    "Mobile network",
    "5G",
    "sim"
   ],
   [
    "nav",
    "Hotspot and tethering",
    "Off",
    "hotspot"
   ],
   [
    "tog",
    "Airplane mode",
    "airplane",
    false
   ],
   [
    "nav",
    "Data Saver",
    "Off",
    "datasaver"
   ],
   [
    "nav",
    "VPN",
    "None",
    "vpn"
   ],
   [
    "nav",
    "Private DNS",
    "Automatic",
    "pdns"
   ],
   [
    "nav",
    "Firewall",
    "On",
    "firewall"
   ],
   [
    "nav",
    "SIMs",
    "1",
    "sims"
   ]
  ]
 },
 "internet": {
  "title": "Internet",
  "rows": [
   [
    "tog",
    "Wi-Fi",
    "wifi",
    true
   ],
   [
    "link",
    "Wi-Fi networks",
    "Home",
    "Wifi.dc.html"
   ],
   [
    "nav",
    "Saved networks",
    "4",
    "saved"
   ],
   [
    "nav",
    "Network preferences",
    "",
    "wifiprefs"
   ],
   [
    "hdr",
    "Mobile"
   ],
   [
    "tog",
    "Mobile data",
    "mdata",
    true
   ],
   [
    "nav",
    "Mobile network",
    "5G",
    "sim"
   ],
   [
    "hdr",
    "Usage"
   ],
   [
    "nav",
    "Non-carrier data usage",
    "6.2 GB",
    "wifiusage"
   ]
  ]
 },
 "wifiprefs": {
  "title": "Network preferences",
  "rows": [
   [
    "tog",
    "Turn on Wi-Fi automatically",
    "wifiauto",
    false
   ],
   [
    "tog",
    "Notify about public networks",
    "wifinotify",
    false
   ],
   [
    "tog",
    "Private address for each network",
    "randmac",
    true
   ],
   [
    "tog",
    "Scan for networks when Wi-Fi is off",
    "wifiscan",
    false
   ],
   [
    "nav",
    "Install certificates",
    "",
    "certs"
   ],
   [
    "nav",
    "Wi-Fi Direct",
    "",
    "wifidirect"
   ]
  ]
 },
 "saved": {
  "title": "Saved networks",
  "rows": [
   [
    "val",
    "Home",
    "Secured"
   ],
   [
    "val",
    "Office",
    "Secured"
   ],
   [
    "val",
    "Studio 5G",
    "Secured"
   ],
   [
    "val",
    "Cafe Guest",
    "Open"
   ],
   [
    "btn",
    "Add network",
    false
   ]
  ]
 },
 "wifiusage": {
  "title": "Non-carrier data usage",
  "rows": [
   [
    "val",
    "This month",
    "6.2 GB"
   ],
   [
    "hdr",
    "Apps"
   ],
   [
    "val",
    "Videos",
    "3.1 GB"
   ],
   [
    "val",
    "Browser",
    "1.4 GB"
   ],
   [
    "val",
    "Store",
    "0.9 GB"
   ],
   [
    "val",
    "Mail",
    "0.4 GB"
   ],
   [
    "val",
    "System",
    "0.4 GB"
   ]
  ]
 },
 "certs": {
  "title": "Install certificates",
  "rows": [
   [
    "btn",
    "CA certificate",
    false
   ],
   [
    "btn",
    "VPN and app user certificate",
    false
   ],
   [
    "btn",
    "Wi-Fi certificate",
    false
   ],
   [
    "nav",
    "Trusted credentials",
    "",
    "trusted"
   ]
  ]
 },
 "trusted": {
  "title": "Trusted credentials",
  "rows": [
   [
    "hdr",
    "System"
   ],
   [
    "val",
    "System certificates",
    "142"
   ],
   [
    "hdr",
    "User"
   ],
   [
    "val",
    "User certificates",
    "0"
   ]
  ]
 },
 "wifidirect": {
  "title": "Wi-Fi Direct",
  "rows": [
   [
    "val",
    "This device",
    "Wild OS phone"
   ],
   [
    "hdr",
    "Nearby devices"
   ],
   [
    "btn",
    "Search",
    false
   ]
  ]
 },
 "sim": {
  "title": "Mobile network",
  "rows": [
   [
    "tog",
    "Mobile data",
    "mdata",
    true
   ],
   [
    "tog",
    "Roaming",
    "roam",
    false
   ],
   [
    "nav",
    "App data usage",
    "2.1 GB",
    "appdata"
   ],
   [
    "nav",
    "Data warning and limit",
    "",
    "datalimit"
   ],
   [
    "hdr",
    "Calls and texts"
   ],
   [
    "tog",
    "VoLTE",
    "volte",
    true
   ],
   [
    "tog",
    "Wi-Fi calling",
    "wificall",
    false
   ],
   [
    "hdr",
    "Network"
   ],
   [
    "nav",
    "Preferred network type",
    "5G",
    "nettype"
   ],
   [
    "tog",
    "Allow 2G",
    "allow2g",
    false
   ],
   [
    "tog",
    "Select network automatically",
    "autonet",
    true
   ],
   [
    "nav",
    "Access point names",
    "",
    "apn"
   ],
   [
    "hdr",
    "Security"
   ],
   [
    "nav",
    "SIM PIN",
    "Off",
    "simpin"
   ],
   [
    "val",
    "Carrier",
    "Network"
   ]
  ]
 },
 "nettype": {
  "title": "Preferred network type",
  "rows": [
   [
    "rad",
    "nettype",
    "5G",
    true
   ],
   [
    "rad",
    "nettype",
    "4G",
    false
   ],
   [
    "rad",
    "nettype",
    "3G",
    false
   ],
   [
    "rad",
    "nettype",
    "2G",
    false
   ]
  ]
 },
 "appdata": {
  "title": "App data usage",
  "rows": [
   [
    "val",
    "This cycle",
    "2.1 GB"
   ],
   [
    "hdr",
    "Apps"
   ],
   [
    "val",
    "Maps",
    "640 MB"
   ],
   [
    "val",
    "Signal",
    "410 MB"
   ],
   [
    "val",
    "Browser",
    "390 MB"
   ],
   [
    "val",
    "Mail",
    "220 MB"
   ],
   [
    "val",
    "System",
    "180 MB"
   ]
  ]
 },
 "datalimit": {
  "title": "Data warning and limit",
  "rows": [
   [
    "val",
    "Usage cycle reset",
    "1st of the month"
   ],
   [
    "tog",
    "Set data warning",
    "warn",
    true
   ],
   [
    "val",
    "Data warning",
    "8 GB"
   ],
   [
    "tog",
    "Set data limit",
    "limit",
    false
   ]
  ]
 },
 "apn": {
  "title": "Access point names",
  "rows": [
   [
    "rad",
    "apn",
    "Default",
    true
   ],
   [
    "rad",
    "apn",
    "MMS",
    false
   ],
   [
    "btn",
    "Add",
    false
   ],
   [
    "btn",
    "Reset to default",
    false
   ]
  ]
 },
 "simpin": {
  "title": "SIM PIN",
  "rows": [
   [
    "tog",
    "Lock SIM",
    "simlock",
    false
   ],
   [
    "btn",
    "Change SIM PIN",
    false
   ]
  ]
 },
 "hotspot": {
  "title": "Hotspot and tethering",
  "rows": [
   [
    "nav",
    "Wi-Fi hotspot",
    "Off",
    "hotspotwifi"
   ],
   [
    "tog",
    "USB tethering",
    "usbtether",
    false
   ],
   [
    "tog",
    "Bluetooth tethering",
    "bttether",
    false
   ],
   [
    "tog",
    "Ethernet tethering",
    "ethtether",
    false
   ]
  ]
 },
 "hotspotwifi": {
  "title": "Wi-Fi hotspot",
  "rows": [
   [
    "tog",
    "Use Wi-Fi hotspot",
    "hotspoton",
    false
   ],
   [
    "val",
    "Hotspot name",
    "Wild OS phone"
   ],
   [
    "nav",
    "Security",
    "WPA3",
    "hssec"
   ],
   [
    "val",
    "Hotspot password",
    "••••••••"
   ],
   [
    "btn",
    "Share with QR code",
    false
   ],
   [
    "hdr",
    "Advanced"
   ],
   [
    "tog",
    "Turn off automatically",
    "hsauto",
    true
   ],
   [
    "nav",
    "Band",
    "Auto",
    "hsband"
   ],
   [
    "tog",
    "Hide network",
    "hshide",
    false
   ],
   [
    "tog",
    "Extend compatibility",
    "hscompat",
    false
   ],
   [
    "val",
    "Connected devices",
    "None"
   ]
  ]
 },
 "hssec": {
  "title": "Security",
  "rows": [
   [
    "rad",
    "hssec",
    "WPA3",
    true
   ],
   [
    "rad",
    "hssec",
    "WPA2 and WPA3",
    false
   ],
   [
    "rad",
    "hssec",
    "WPA2",
    false
   ],
   [
    "rad",
    "hssec",
    "None",
    false
   ]
  ]
 },
 "hsband": {
  "title": "Band",
  "rows": [
   [
    "rad",
    "hsband",
    "Auto",
    true
   ],
   [
    "rad",
    "hsband",
    "2.4 GHz",
    false
   ],
   [
    "rad",
    "hsband",
    "5 GHz",
    false
   ]
  ]
 },
 "datasaver": {
  "title": "Data Saver",
  "rows": [
   [
    "tog",
    "Use Data Saver",
    "datasaver",
    false
   ],
   [
    "nav",
    "Unrestricted data",
    "0 apps",
    "unrestricted"
   ]
  ]
 },
 "unrestricted": {
  "title": "Unrestricted data",
  "rows": [
   [
    "tog",
    "Signal",
    "ur1",
    false
   ],
   [
    "tog",
    "Mail",
    "ur2",
    false
   ],
   [
    "tog",
    "Maps",
    "ur3",
    false
   ]
  ]
 },
 "vpn": {
  "title": "VPN",
  "rows": [
   [
    "btn",
    "Add VPN",
    false
   ],
   [
    "hdr",
    "Saved"
   ],
   [
    "val",
    "WireGuard: Home",
    "Not connected"
   ],
   [
    "hdr",
    "Options"
   ],
   [
    "tog",
    "Always-on VPN",
    "aovpn",
    false
   ],
   [
    "tog",
    "Block connections without VPN",
    "killswitch",
    false
   ]
  ]
 },
 "pdns": {
  "title": "Private DNS",
  "rows": [
   [
    "rad",
    "pdns",
    "Off",
    false
   ],
   [
    "rad",
    "pdns",
    "Automatic",
    true
   ],
   [
    "rad",
    "pdns",
    "Cloudflare",
    false
   ],
   [
    "rad",
    "pdns",
    "Quad9",
    false
   ],
   [
    "rad",
    "pdns",
    "Custom hostname",
    false
   ],
   [
    "val",
    "Hostname",
    "dns.quad9.net"
   ]
  ]
 },
 "firewall": {
  "title": "Firewall",
  "rows": [
   [
    "tog",
    "Block incoming connections",
    "fwin",
    true
   ],
   [
    "tog",
    "Allow local network discovery",
    "fwlan",
    false
   ],
   [
    "nav",
    "Network access per app",
    "",
    "netperm"
   ]
  ]
 },
 "netperm": {
  "title": "Network access",
  "rows": [
   [
    "tog",
    "Calculator",
    "np1",
    false
   ],
   [
    "tog",
    "Notes",
    "np2",
    false
   ],
   [
    "tog",
    "Signal",
    "np3",
    true
   ],
   [
    "tog",
    "Browser",
    "np4",
    true
   ],
   [
    "tog",
    "Weather",
    "np5",
    true
   ]
  ]
 },
 "sims": {
  "title": "SIMs",
  "rows": [
   [
    "val",
    "SIM 1",
    "Network"
   ],
   [
    "tog",
    "Use SIM",
    "usesim",
    true
   ],
   [
    "btn",
    "Add eSIM",
    false
   ],
   [
    "btn",
    "Erase eSIM",
    true
   ]
  ]
 },
 "devices": {
  "title": "Connected devices",
  "rows": [
   [
    "btn",
    "Pair new device",
    false
   ],
   [
    "hdr",
    "Saved devices"
   ],
   [
    "val",
    "Earbuds",
    "Connected"
   ],
   [
    "val",
    "Speaker",
    ""
   ],
   [
    "val",
    "Car",
    ""
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "Connection preferences",
    "",
    "connprefs"
   ]
  ]
 },
 "connprefs": {
  "title": "Connection preferences",
  "rows": [
   [
    "nav",
    "Bluetooth",
    "On",
    "bt"
   ],
   [
    "tog",
    "NFC",
    "nfc",
    false
   ],
   [
    "nav",
    "Cast",
    "",
    "cast"
   ],
   [
    "nav",
    "Printing",
    "Off",
    "print"
   ],
   [
    "nav",
    "USB",
    "File transfer",
    "usb"
   ],
   [
    "nav",
    "Wild OS PC",
    "Not linked",
    "pclink"
   ],
   [
    "nav",
    "Nearby sharing",
    "Contacts only",
    "nearby"
   ]
  ]
 },
 "bt": {
  "title": "Bluetooth",
  "rows": [
   [
    "tog",
    "Use Bluetooth",
    "bton",
    true
   ],
   [
    "val",
    "Device name",
    "Wild OS phone"
   ],
   [
    "btn",
    "Pair new device",
    false
   ],
   [
    "nav",
    "Received files",
    "",
    "btfiles"
   ],
   [
    "tog",
    "Turn off Bluetooth when idle",
    "btidle",
    true
   ]
  ]
 },
 "btfiles": {
  "title": "Received files",
  "rows": [
   [
    "val",
    "Nothing received yet",
    ""
   ]
  ]
 },
 "cast": {
  "title": "Cast",
  "rows": [
   [
    "tog",
    "Enable wireless display",
    "castwd",
    false
   ],
   [
    "hdr",
    "Nearby"
   ],
   [
    "btn",
    "Search",
    false
   ]
  ]
 },
 "print": {
  "title": "Printing",
  "rows": [
   [
    "tog",
    "Default print service",
    "printsvc",
    false
   ],
   [
    "btn",
    "Add service",
    false
   ]
  ]
 },
 "usb": {
  "title": "USB",
  "rows": [
   [
    "rad",
    "usb",
    "File transfer",
    true
   ],
   [
    "rad",
    "usb",
    "USB tethering",
    false
   ],
   [
    "rad",
    "usb",
    "MIDI",
    false
   ],
   [
    "rad",
    "usb",
    "Photos (PTP)",
    false
   ],
   [
    "rad",
    "usb",
    "No data transfer",
    false
   ],
   [
    "hdr",
    "USB controlled by"
   ],
   [
    "rad",
    "usbctl",
    "This phone",
    true
   ],
   [
    "rad",
    "usbctl",
    "Connected device",
    false
   ]
  ]
 },
 "pclink": {
  "title": "Wild OS PC",
  "rows": [
   [
    "btn",
    "Link a PC",
    false
   ],
   [
    "tog",
    "Show texts on PC",
    "pctexts",
    true
   ],
   [
    "tog",
    "Show notifications on PC",
    "pcnotif",
    true
   ],
   [
    "tog",
    "Use phone internet",
    "pcnet",
    false
   ]
  ]
 },
 "nearby": {
  "title": "Nearby sharing",
  "rows": [
   [
    "tog",
    "Use nearby sharing",
    "nearbyon",
    true
   ],
   [
    "rad",
    "nearbyvis",
    "Contacts only",
    true
   ],
   [
    "rad",
    "nearbyvis",
    "Everyone for 10 minutes",
    false
   ],
   [
    "rad",
    "nearbyvis",
    "No one",
    false
   ]
  ]
 },
 "apps": {
  "title": "Apps",
  "rows": [
   [
    "hdr",
    "Recently opened"
   ],
   [
    "val",
    "Mail",
    "2 min ago"
   ],
   [
    "val",
    "Signal",
    "15 min ago"
   ],
   [
    "val",
    "Camera",
    "1 hr ago"
   ],
   [
    "nav",
    "See all 42 apps",
    "",
    "allapps"
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "Default apps",
    "",
    "defaults"
   ],
   [
    "nav",
    "Screen time",
    "2 h 14 min",
    "screentime"
   ],
   [
    "nav",
    "Unused apps",
    "0",
    "unused"
   ],
   [
    "nav",
    "App battery usage",
    "",
    "appbattery"
   ],
   [
    "nav",
    "Special app access",
    "",
    "special"
   ],
   [
    "nav",
    "Permissions",
    "",
    "permissions"
   ]
  ]
 },
 "allapps": {
  "title": "All apps",
  "rows": [
   [
    "val",
    "Authenticator",
    ""
   ],
   [
    "val",
    "Browser",
    ""
   ],
   [
    "val",
    "Calls",
    ""
   ],
   [
    "val",
    "Camera",
    ""
   ],
   [
    "val",
    "Mail",
    ""
   ],
   [
    "val",
    "Music",
    ""
   ],
   [
    "val",
    "Pictures",
    ""
   ],
   [
    "val",
    "Signal",
    ""
   ],
   [
    "val",
    "Store",
    ""
   ],
   [
    "val",
    "Telegram",
    ""
   ],
   [
    "val",
    "Texts",
    ""
   ],
   [
    "val",
    "Videos",
    ""
   ],
   [
    "val",
    "Weather",
    ""
   ],
   [
    "val",
    "Write",
    ""
   ]
  ]
 },
 "defaults": {
  "title": "Default apps",
  "rows": [
   [
    "nav",
    "Browser",
    "Browser",
    "defbrowser"
   ],
   [
    "nav",
    "Calls",
    "Calls",
    "defcalls"
   ],
   [
    "nav",
    "Texts",
    "Texts",
    "deftexts"
   ],
   [
    "nav",
    "Home",
    "Wild OS",
    "defhome"
   ],
   [
    "nav",
    "Opening links",
    "",
    "links"
   ]
  ]
 },
 "defbrowser": {
  "title": "Browser",
  "rows": [
   [
    "rad",
    "defbrowser",
    "Browser",
    true
   ],
   [
    "rad",
    "defbrowser",
    "Firefox",
    false
   ],
   [
    "rad",
    "defbrowser",
    "None",
    false
   ]
  ]
 },
 "defcalls": {
  "title": "Calls",
  "rows": [
   [
    "rad",
    "defcalls",
    "Calls",
    true
   ]
  ]
 },
 "deftexts": {
  "title": "Texts",
  "rows": [
   [
    "rad",
    "deftexts",
    "Texts",
    true
   ],
   [
    "rad",
    "deftexts",
    "Signal",
    false
   ]
  ]
 },
 "defhome": {
  "title": "Home",
  "rows": [
   [
    "rad",
    "defhome",
    "Wild OS",
    true
   ]
  ]
 },
 "links": {
  "title": "Opening links",
  "rows": [
   [
    "tog",
    "Instant links",
    "instant",
    false
   ],
   [
    "hdr",
    "Apps"
   ],
   [
    "val",
    "Mail",
    "Opens supported links"
   ],
   [
    "val",
    "Signal",
    "Opens supported links"
   ]
  ]
 },
 "screentime": {
  "title": "Screen time",
  "rows": [
   [
    "val",
    "Today",
    "2 h 14 min"
   ],
   [
    "hdr",
    "Most used"
   ],
   [
    "val",
    "Browser",
    "48 min"
   ],
   [
    "val",
    "Signal",
    "31 min"
   ],
   [
    "val",
    "Videos",
    "22 min"
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "Bedtime mode",
    "",
    "bedtime"
   ],
   [
    "nav",
    "Focus mode",
    "",
    "focus"
   ]
  ]
 },
 "unused": {
  "title": "Unused apps",
  "rows": [
   [
    "tog",
    "Pause activity if unused",
    "pauseunused",
    true
   ],
   [
    "val",
    "No unused apps",
    ""
   ]
  ]
 },
 "appbattery": {
  "title": "App battery usage",
  "rows": [
   [
    "val",
    "Browser",
    "12%"
   ],
   [
    "val",
    "Signal",
    "8%"
   ],
   [
    "val",
    "Videos",
    "6%"
   ],
   [
    "val",
    "Camera",
    "4%"
   ]
  ]
 },
 "special": {
  "title": "Special app access",
  "rows": [
   [
    "nav",
    "All files access",
    "1 app",
    "sp1"
   ],
   [
    "nav",
    "Display over other apps",
    "0 apps",
    "sp2"
   ],
   [
    "nav",
    "Install unknown apps",
    "0 apps",
    "sp3"
   ],
   [
    "nav",
    "Alarms and reminders",
    "2 apps",
    "sp4"
   ],
   [
    "nav",
    "Notification access",
    "0 apps",
    "sp5"
   ],
   [
    "nav",
    "Usage access",
    "0 apps",
    "sp6"
   ],
   [
    "nav",
    "Picture-in-picture",
    "2 apps",
    "sp7"
   ],
   [
    "nav",
    "Modify system settings",
    "0 apps",
    "sp8"
   ],
   [
    "nav",
    "Exact alarm",
    "1 app",
    "sp9"
   ]
  ]
 },
 "sp1": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa1",
    false
   ],
   [
    "tog",
    "Files",
    "spb1",
    true
   ],
   [
    "tog",
    "Clock",
    "spc1",
    false
   ]
  ]
 },
 "sp2": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa2",
    false
   ],
   [
    "tog",
    "Files",
    "spb2",
    false
   ],
   [
    "tog",
    "Clock",
    "spc2",
    false
   ]
  ]
 },
 "sp3": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa3",
    false
   ],
   [
    "tog",
    "Files",
    "spb3",
    false
   ],
   [
    "tog",
    "Clock",
    "spc3",
    false
   ]
  ]
 },
 "sp4": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa4",
    false
   ],
   [
    "tog",
    "Files",
    "spb4",
    false
   ],
   [
    "tog",
    "Clock",
    "spc4",
    true
   ]
  ]
 },
 "sp5": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa5",
    false
   ],
   [
    "tog",
    "Files",
    "spb5",
    false
   ],
   [
    "tog",
    "Clock",
    "spc5",
    false
   ]
  ]
 },
 "sp6": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa6",
    false
   ],
   [
    "tog",
    "Files",
    "spb6",
    false
   ],
   [
    "tog",
    "Clock",
    "spc6",
    false
   ]
  ]
 },
 "sp7": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa7",
    true
   ],
   [
    "tog",
    "Files",
    "spb7",
    false
   ],
   [
    "tog",
    "Clock",
    "spc7",
    false
   ]
  ]
 },
 "sp8": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa8",
    false
   ],
   [
    "tog",
    "Files",
    "spb8",
    false
   ],
   [
    "tog",
    "Clock",
    "spc8",
    false
   ]
  ]
 },
 "sp9": {
  "title": "App access",
  "rows": [
   [
    "tog",
    "Videos",
    "spa9",
    false
   ],
   [
    "tog",
    "Files",
    "spb9",
    false
   ],
   [
    "tog",
    "Clock",
    "spc9",
    true
   ]
  ]
 },
 "permissions": {
  "title": "Permissions",
  "rows": [
   [
    "nav",
    "Camera",
    "1 of 6 apps",
    "perm_cam"
   ],
   [
    "nav",
    "Microphone",
    "2 of 5 apps",
    "perm_mic"
   ],
   [
    "nav",
    "Location",
    "1 of 4 apps",
    "perm_loc"
   ],
   [
    "nav",
    "Contacts",
    "3 apps",
    "perm_con"
   ],
   [
    "nav",
    "Files and media",
    "4 apps",
    "perm_files"
   ],
   [
    "nav",
    "Nearby devices",
    "1 app",
    "perm_near"
   ],
   [
    "nav",
    "Network",
    "5 apps",
    "netperm"
   ],
   [
    "nav",
    "Sensors",
    "0 apps",
    "perm_sens"
   ],
   [
    "nav",
    "Notifications",
    "12 apps",
    "appnotif"
   ]
  ]
 },
 "perm_cam": {
  "title": "Camera",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Camera",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_mic": {
  "title": "Microphone",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_loc": {
  "title": "Location",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_con": {
  "title": "Contacts",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_files": {
  "title": "Files and media",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_near": {
  "title": "Nearby devices",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "perm_sens": {
  "title": "Sensors",
  "rows": [
   [
    "hdr",
    "Allowed"
   ],
   [
    "val",
    "Calls",
    "Only while using"
   ],
   [
    "hdr",
    "Not allowed"
   ],
   [
    "val",
    "Browser",
    "Ask every time"
   ],
   [
    "val",
    "Weather",
    "Not allowed"
   ]
  ]
 },
 "notif": {
  "title": "Notifications",
  "rows": [
   [
    "nav",
    "App notifications",
    "",
    "appnotif"
   ],
   [
    "nav",
    "Notification history",
    "On",
    "nhist"
   ],
   [
    "nav",
    "Conversations",
    "",
    "convos"
   ],
   [
    "hdr",
    "Privacy"
   ],
   [
    "nav",
    "Notifications on lock screen",
    "Count only",
    "lockn"
   ],
   [
    "tog",
    "Sensitive notifications",
    "sensitive",
    false
   ],
   [
    "hdr",
    "General"
   ],
   [
    "nav",
    "Do not disturb",
    "Off",
    "dnd"
   ],
   [
    "tog",
    "Notification cooldown",
    "cooldown",
    true
   ],
   [
    "tog",
    "Snooze notifications",
    "snooze",
    false
   ],
   [
    "tog",
    "Flash notifications",
    "flash",
    false
   ],
   [
    "tog",
    "Bubbles",
    "bubbles",
    true
   ],
   [
    "tog",
    "Notification dot on app icon",
    "dots",
    true
   ]
  ]
 },
 "appnotif": {
  "title": "App notifications",
  "rows": [
   [
    "tog",
    "Calls",
    "n_Calls",
    true
   ],
   [
    "tog",
    "Mail",
    "n_Mail",
    true
   ],
   [
    "tog",
    "Signal",
    "n_Signal",
    true
   ],
   [
    "tog",
    "Store",
    "n_Store",
    true
   ],
   [
    "tog",
    "Telegram",
    "n_Telegram",
    true
   ],
   [
    "tog",
    "Texts",
    "n_Texts",
    true
   ],
   [
    "tog",
    "Weather",
    "n_Weather",
    true
   ]
  ]
 },
 "nhist": {
  "title": "Notification history",
  "rows": [
   [
    "tog",
    "Use notification history",
    "nhiston",
    true
   ],
   [
    "hdr",
    "Recently dismissed"
   ],
   [
    "val",
    "Mail",
    "New message"
   ],
   [
    "val",
    "Store",
    "2 updates installed"
   ]
  ]
 },
 "convos": {
  "title": "Conversations",
  "rows": [
   [
    "hdr",
    "Priority"
   ],
   [
    "val",
    "Sam",
    "Signal"
   ],
   [
    "hdr",
    "Recent"
   ],
   [
    "val",
    "Team chat",
    "Telegram"
   ],
   [
    "val",
    "Alex",
    "Texts"
   ]
  ]
 },
 "lockn": {
  "title": "Notifications on lock screen",
  "rows": [
   [
    "rad",
    "lockn",
    "Show all",
    false
   ],
   [
    "rad",
    "lockn",
    "Hide silent",
    false
   ],
   [
    "rad",
    "lockn",
    "Count only",
    true
   ],
   [
    "rad",
    "lockn",
    "Don't show",
    false
   ]
  ]
 },
 "battery": {
  "title": "Battery",
  "rows": [
   [
    "meter",
    "Battery",
    "82",
    "Until tomorrow 09:00"
   ],
   [
    "nav",
    "Battery usage",
    "",
    "battusage"
   ],
   [
    "nav",
    "Battery Saver",
    "Off",
    "saver"
   ],
   [
    "nav",
    "Charging",
    "Limit to 80%",
    "charging"
   ],
   [
    "tog",
    "Battery percentage",
    "battpct",
    true
   ],
   [
    "val",
    "Battery health",
    "Normal"
   ]
  ]
 },
 "battusage": {
  "title": "Battery usage",
  "rows": [
   [
    "val",
    "Since full charge",
    "11 h"
   ],
   [
    "hdr",
    "Apps"
   ],
   [
    "val",
    "Screen",
    "28%"
   ],
   [
    "val",
    "Browser",
    "12%"
   ],
   [
    "val",
    "Signal",
    "8%"
   ],
   [
    "val",
    "Videos",
    "6%"
   ],
   [
    "val",
    "System",
    "5%"
   ]
  ]
 },
 "saver": {
  "title": "Battery Saver",
  "rows": [
   [
    "tog",
    "Use Battery Saver",
    "saveron",
    false
   ],
   [
    "nav",
    "Set a schedule",
    "At 15%",
    "saversched"
   ],
   [
    "tog",
    "Turn off when charged",
    "saveroff",
    true
   ],
   [
    "tog",
    "Extreme saver",
    "extreme",
    false
   ]
  ]
 },
 "saversched": {
  "title": "Schedule",
  "rows": [
   [
    "rad",
    "saversched",
    "No schedule",
    false
   ],
   [
    "rad",
    "saversched",
    "At 10%",
    false
   ],
   [
    "rad",
    "saversched",
    "At 15%",
    true
   ],
   [
    "rad",
    "saversched",
    "At 20%",
    false
   ]
  ]
 },
 "charging": {
  "title": "Charging",
  "rows": [
   [
    "rad",
    "charging",
    "Limit to 80%",
    true
   ],
   [
    "rad",
    "charging",
    "Adaptive",
    false
   ],
   [
    "rad",
    "charging",
    "Always charge to 100%",
    false
   ],
   [
    "tog",
    "Charging sound",
    "chsound",
    true
   ]
  ]
 },
 "storage": {
  "title": "Storage",
  "rows": [
   [
    "meter",
    "Used",
    "34",
    "85 GB of 256 GB"
   ],
   [
    "val",
    "Apps",
    "22 GB"
   ],
   [
    "val",
    "Pictures",
    "18 GB"
   ],
   [
    "val",
    "Videos",
    "9 GB"
   ],
   [
    "val",
    "Audio",
    "3 GB"
   ],
   [
    "val",
    "Documents",
    "2 GB"
   ],
   [
    "val",
    "Wild OS",
    "14 GB"
   ],
   [
    "val",
    "Trash",
    "120 MB"
   ],
   [
    "hdr",
    ""
   ],
   [
    "btn",
    "Free up space",
    false
   ],
   [
    "tog",
    "Storage manager",
    "storagemgr",
    true
   ]
  ]
 },
 "sound": {
  "title": "Sound and vibration",
  "rows": [
   [
    "sld",
    "Media",
    "vol_media",
    62
   ],
   [
    "sld",
    "Calls",
    "vol_call",
    70
   ],
   [
    "sld",
    "Ring and notifications",
    "vol_ring",
    55
   ],
   [
    "sld",
    "Alarms",
    "vol_alarm",
    80
   ],
   [
    "hdr",
    "When the phone rings"
   ],
   [
    "rad",
    "ringmode",
    "Ring and vibrate",
    true
   ],
   [
    "rad",
    "ringmode",
    "Vibrate only",
    false
   ],
   [
    "rad",
    "ringmode",
    "Silent",
    false
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "Do not disturb",
    "Off",
    "dnd"
   ],
   [
    "nav",
    "Vibration and haptics",
    "",
    "haptics"
   ],
   [
    "nav",
    "Media",
    "",
    "media"
   ],
   [
    "nav",
    "Spatial audio",
    "Off",
    "spatial"
   ],
   [
    "hdr",
    "Sounds"
   ],
   [
    "nav",
    "Phone ringtone",
    "Tide",
    "ringtone"
   ],
   [
    "nav",
    "Notification sound",
    "Drop",
    "nsound"
   ],
   [
    "nav",
    "Alarm sound",
    "Rise",
    "asound"
   ],
   [
    "hdr",
    "Other"
   ],
   [
    "tog",
    "Dial pad tones",
    "dtmf",
    true
   ],
   [
    "tog",
    "Screen lock sound",
    "locksound",
    false
   ],
   [
    "tog",
    "Charging sounds",
    "chsound",
    true
   ],
   [
    "tog",
    "Touch sounds",
    "touchsound",
    false
   ]
  ]
 },
 "haptics": {
  "title": "Vibration and haptics",
  "rows": [
   [
    "tog",
    "Use vibration and haptics",
    "hapon",
    true
   ],
   [
    "hdr",
    "Strength"
   ],
   [
    "rad",
    "hapstr",
    "Light",
    false
   ],
   [
    "rad",
    "hapstr",
    "Medium",
    true
   ],
   [
    "rad",
    "hapstr",
    "Strong",
    false
   ],
   [
    "hdr",
    ""
   ],
   [
    "tog",
    "Ring vibration",
    "vring",
    true
   ],
   [
    "tog",
    "Notification vibration",
    "vnotif",
    true
   ],
   [
    "tog",
    "Alarm vibration",
    "valarm",
    true
   ],
   [
    "tog",
    "Touch feedback",
    "vtouch",
    true
   ],
   [
    "tog",
    "Keyboard vibration",
    "vkey",
    true
   ]
  ]
 },
 "media": {
  "title": "Media",
  "rows": [
   [
    "tog",
    "Show player on lock screen",
    "mlock",
    true
   ],
   [
    "tog",
    "Pin player in pulldown",
    "mpin",
    true
   ],
   [
    "tog",
    "Resume after restart",
    "mresume",
    false
   ]
  ]
 },
 "spatial": {
  "title": "Spatial audio",
  "rows": [
   [
    "tog",
    "Use spatial audio",
    "spat",
    false
   ],
   [
    "tog",
    "Head tracking",
    "head",
    false
   ]
  ]
 },
 "ringtone": {
  "title": "Phone ringtone",
  "rows": [
   [
    "rad",
    "ringtone",
    "Tide",
    true
   ],
   [
    "rad",
    "ringtone",
    "Glass",
    false
   ],
   [
    "rad",
    "ringtone",
    "Pulse",
    false
   ],
   [
    "rad",
    "ringtone",
    "Orbit",
    false
   ],
   [
    "rad",
    "ringtone",
    "Silent",
    false
   ]
  ]
 },
 "nsound": {
  "title": "Notification sound",
  "rows": [
   [
    "rad",
    "nsound",
    "Drop",
    true
   ],
   [
    "rad",
    "nsound",
    "Chime",
    false
   ],
   [
    "rad",
    "nsound",
    "Pop",
    false
   ],
   [
    "rad",
    "nsound",
    "None",
    false
   ]
  ]
 },
 "asound": {
  "title": "Alarm sound",
  "rows": [
   [
    "rad",
    "asound",
    "Rise",
    true
   ],
   [
    "rad",
    "asound",
    "Bells",
    false
   ],
   [
    "rad",
    "asound",
    "Dawn",
    false
   ]
  ]
 },
 "dnd": {
  "title": "Do not disturb",
  "rows": [
   [
    "tog",
    "Do not disturb",
    "dndon",
    false
   ],
   [
    "nav",
    "People",
    "Starred contacts",
    "dndpeople"
   ],
   [
    "nav",
    "Apps",
    "None",
    "dndapps"
   ],
   [
    "nav",
    "Alarms and other sounds",
    "Alarms",
    "dndalarms"
   ],
   [
    "nav",
    "Schedules",
    "",
    "modes"
   ]
  ]
 },
 "dndpeople": {
  "title": "People",
  "rows": [
   [
    "rad",
    "dndpeople",
    "Starred contacts",
    true
   ],
   [
    "rad",
    "dndpeople",
    "All contacts",
    false
   ],
   [
    "rad",
    "dndpeople",
    "No one",
    false
   ],
   [
    "tog",
    "Repeat callers",
    "repeat",
    true
   ]
  ]
 },
 "dndapps": {
  "title": "Apps",
  "rows": [
   [
    "btn",
    "Add apps",
    false
   ]
  ]
 },
 "dndalarms": {
  "title": "Alarms and other sounds",
  "rows": [
   [
    "tog",
    "Alarms",
    "dnda1",
    true
   ],
   [
    "tog",
    "Media",
    "dnda2",
    false
   ],
   [
    "tog",
    "Touch sounds",
    "dnda3",
    false
   ],
   [
    "tog",
    "Reminders",
    "dnda4",
    false
   ],
   [
    "tog",
    "Calendar events",
    "dnda5",
    false
   ]
  ]
 },
 "display": {
  "title": "Display and touch",
  "rows": [
   [
    "sld",
    "Brightness",
    "bright",
    64
   ],
   [
    "tog",
    "Adaptive brightness",
    "adbright",
    true
   ],
   [
    "hdr",
    "Look"
   ],
   [
    "tog",
    "Dark theme",
    "dark",
    true
   ],
   [
    "nav",
    "Night Light",
    "Off",
    "night"
   ],
   [
    "nav",
    "Colours",
    "Natural",
    "colours"
   ],
   [
    "link",
    "Wallpaper and style",
    "",
    "Style.dc.html"
   ],
   [
    "hdr",
    "Text and size"
   ],
   [
    "nav",
    "Display size and text",
    "",
    "textsize"
   ],
   [
    "hdr",
    "Lock display"
   ],
   [
    "nav",
    "Screen timeout",
    "30 seconds",
    "timeout"
   ],
   [
    "tog",
    "Always show time and info",
    "aod",
    false
   ],
   [
    "tog",
    "Double tap to wake",
    "dtw",
    true
   ],
   [
    "tog",
    "Tap to wake",
    "ttw",
    true
   ],
   [
    "tog",
    "Lift to wake",
    "ltw",
    false
   ],
   [
    "tog",
    "Wake for notifications",
    "wfn",
    true
   ],
   [
    "hdr",
    "Other"
   ],
   [
    "tog",
    "Auto-rotate screen",
    "rotate",
    false
   ],
   [
    "tog",
    "Screen protector mode",
    "protector",
    false
   ],
   [
    "tog",
    "Prevent accidental touches",
    "pocket",
    true
   ]
  ]
 },
 "night": {
  "title": "Night Light",
  "rows": [
   [
    "tog",
    "Use Night Light",
    "nighton",
    false
   ],
   [
    "sld",
    "Intensity",
    "nightint",
    50
   ],
   [
    "nav",
    "Schedule",
    "Sunset to sunrise",
    "nightsched"
   ]
  ]
 },
 "nightsched": {
  "title": "Schedule",
  "rows": [
   [
    "rad",
    "nightsched",
    "None",
    false
   ],
   [
    "rad",
    "nightsched",
    "Sunset to sunrise",
    true
   ],
   [
    "rad",
    "nightsched",
    "Custom time",
    false
   ]
  ]
 },
 "colours": {
  "title": "Colours",
  "rows": [
   [
    "rad",
    "colours",
    "Natural",
    true
   ],
   [
    "rad",
    "colours",
    "Boosted",
    false
   ],
   [
    "rad",
    "colours",
    "Adaptive",
    false
   ]
  ]
 },
 "textsize": {
  "title": "Display size and text",
  "rows": [
   [
    "sld",
    "Font size",
    "font",
    40
   ],
   [
    "sld",
    "Display size",
    "dsize",
    40
   ],
   [
    "tog",
    "Bold text",
    "bold",
    false
   ],
   [
    "tog",
    "High contrast text",
    "hct",
    false
   ],
   [
    "btn",
    "Reset settings",
    false
   ]
  ]
 },
 "timeout": {
  "title": "Screen timeout",
  "rows": [
   [
    "rad",
    "timeout",
    "15 seconds",
    false
   ],
   [
    "rad",
    "timeout",
    "30 seconds",
    true
   ],
   [
    "rad",
    "timeout",
    "1 minute",
    false
   ],
   [
    "rad",
    "timeout",
    "2 minutes",
    false
   ],
   [
    "rad",
    "timeout",
    "5 minutes",
    false
   ],
   [
    "rad",
    "timeout",
    "10 minutes",
    false
   ]
  ]
 },
 "a11y": {
  "title": "Accessibility",
  "rows": [
   [
    "hdr",
    "Screen reader"
   ],
   [
    "tog",
    "Screen reader",
    "reader",
    false
   ],
   [
    "tog",
    "Select to speak",
    "sts",
    false
   ],
   [
    "hdr",
    "Display"
   ],
   [
    "nav",
    "Display size and text",
    "",
    "textsize"
   ],
   [
    "nav",
    "Colour and motion",
    "",
    "colourmotion"
   ],
   [
    "tog",
    "Extra dim",
    "dim",
    false
   ],
   [
    "nav",
    "Magnification",
    "Off",
    "magnify"
   ],
   [
    "hdr",
    "Interaction"
   ],
   [
    "nav",
    "Interaction controls",
    "",
    "interaction"
   ],
   [
    "hdr",
    "Audio"
   ],
   [
    "nav",
    "Captions",
    "Off",
    "captions"
   ],
   [
    "nav",
    "Hearing devices",
    "",
    "hearing"
   ],
   [
    "nav",
    "Audio adjustments",
    "",
    "audioadj"
   ]
  ]
 },
 "colourmotion": {
  "title": "Colour and motion",
  "rows": [
   [
    "tog",
    "Colour correction",
    "cc",
    false
   ],
   [
    "tog",
    "Colour inversion",
    "ci",
    false
   ],
   [
    "tog",
    "Remove animations",
    "noanim",
    false
   ],
   [
    "tog",
    "Reduce motion",
    "reducemotion",
    false
   ],
   [
    "tog",
    "Large mouse pointer",
    "bigptr",
    false
   ]
  ]
 },
 "magnify": {
  "title": "Magnification",
  "rows": [
   [
    "tog",
    "Magnification shortcut",
    "mag",
    false
   ],
   [
    "tog",
    "Follow typing",
    "magtype",
    true
   ]
  ]
 },
 "interaction": {
  "title": "Interaction controls",
  "rows": [
   [
    "tog",
    "Accessibility menu",
    "amenu",
    false
   ],
   [
    "nav",
    "Touch and hold delay",
    "Short",
    "holddelay"
   ],
   [
    "nav",
    "Time to take action",
    "Default",
    "actiontime"
   ],
   [
    "tog",
    "Power button ends call",
    "pwrend",
    false
   ],
   [
    "tog",
    "Vibration feedback",
    "vfeed",
    true
   ]
  ]
 },
 "holddelay": {
  "title": "Touch and hold delay",
  "rows": [
   [
    "rad",
    "holddelay",
    "Short",
    true
   ],
   [
    "rad",
    "holddelay",
    "Medium",
    false
   ],
   [
    "rad",
    "holddelay",
    "Long",
    false
   ]
  ]
 },
 "actiontime": {
  "title": "Time to take action",
  "rows": [
   [
    "rad",
    "actiontime",
    "Default",
    true
   ],
   [
    "rad",
    "actiontime",
    "10 seconds",
    false
   ],
   [
    "rad",
    "actiontime",
    "30 seconds",
    false
   ],
   [
    "rad",
    "actiontime",
    "1 minute",
    false
   ],
   [
    "rad",
    "actiontime",
    "2 minutes",
    false
   ]
  ]
 },
 "captions": {
  "title": "Captions",
  "rows": [
   [
    "tog",
    "Show captions",
    "capon",
    false
   ],
   [
    "rad",
    "capsize",
    "Small",
    false
   ],
   [
    "rad",
    "capsize",
    "Medium",
    true
   ],
   [
    "rad",
    "capsize",
    "Large",
    false
   ]
  ]
 },
 "hearing": {
  "title": "Hearing devices",
  "rows": [
   [
    "btn",
    "Pair hearing device",
    false
   ],
   [
    "tog",
    "Hearing aid compatibility",
    "hac",
    false
   ]
  ]
 },
 "audioadj": {
  "title": "Audio adjustments",
  "rows": [
   [
    "tog",
    "Mono audio",
    "mono",
    false
   ],
   [
    "sld",
    "Left and right balance",
    "balance",
    50
   ]
  ]
 },
 "security": {
  "title": "Security and privacy",
  "rows": [
   [
    "hdr",
    "Device unlock"
   ],
   [
    "nav",
    "Screen lock",
    "PIN",
    "screenlock"
   ],
   [
    "link",
    "Fingerprint",
    "2",
    "FingerprintSettings.dc.html"
   ],
   [
    "nav",
    "Auto-confirm unlock",
    "On",
    "autoconfirm"
   ],
   [
    "tog",
    "Scramble PIN layout",
    "scramble",
    false
   ],
   [
    "hdr",
    "Privacy"
   ],
   [
    "nav",
    "Permission manager",
    "",
    "permissions"
   ],
   [
    "tog",
    "Camera access",
    "camacc",
    true
   ],
   [
    "tog",
    "Microphone access",
    "micacc",
    true
   ],
   [
    "tog",
    "Sensors access",
    "sensacc",
    true
   ],
   [
    "tog",
    "Show clipboard access",
    "clip",
    true
   ],
   [
    "tog",
    "Show passwords",
    "showpw",
    false
   ],
   [
    "nav",
    "Lock screen",
    "",
    "lockscreen"
   ],
   [
    "hdr",
    "Protection"
   ],
   [
    "tog",
    "Block USB when locked",
    "usbblock",
    true
   ],
   [
    "nav",
    "Auto reboot",
    "18 hours",
    "autoreboot"
   ],
   [
    "tog",
    "Hardened memory",
    "hmalloc",
    true
   ],
   [
    "tog",
    "Exploit protection",
    "exploit",
    true
   ],
   [
    "nav",
    "Device admin apps",
    "0",
    "admins"
   ],
   [
    "val",
    "Encryption",
    "Encrypted"
   ],
   [
    "hdr",
    "Updates"
   ],
   [
    "val",
    "Security update",
    "1 November 2026"
   ],
   [
    "link",
    "Updates",
    "Up to date",
    "Settings.dc.html"
   ]
  ]
 },
 "screenlock": {
  "title": "Screen lock",
  "rows": [
   [
    "rad",
    "screenlock",
    "PIN",
    true
   ],
   [
    "rad",
    "screenlock",
    "Password",
    false
   ],
   [
    "rad",
    "screenlock",
    "Pattern",
    false
   ],
   [
    "rad",
    "screenlock",
    "None",
    false
   ],
   [
    "btn",
    "Change PIN",
    false
   ]
  ]
 },
 "autoconfirm": {
  "title": "Auto-confirm unlock",
  "rows": [
   [
    "tog",
    "Auto-confirm",
    "autoconf",
    true
   ]
  ]
 },
 "lockscreen": {
  "title": "Lock screen",
  "rows": [
   [
    "nav",
    "Notifications",
    "Count only",
    "lockn"
   ],
   [
    "tog",
    "Add users from lock screen",
    "lockusers",
    false
   ],
   [
    "tog",
    "Show media player",
    "lockmedia",
    true
   ],
   [
    "tog",
    "Show controls",
    "lockcontrols",
    true
   ],
   [
    "tog",
    "Lockdown in power menu",
    "lockdown",
    true
   ],
   [
    "link",
    "Customise",
    "",
    "StyleLock.dc.html"
   ]
  ]
 },
 "autoreboot": {
  "title": "Auto reboot",
  "rows": [
   [
    "rad",
    "autoreboot",
    "Off",
    false
   ],
   [
    "rad",
    "autoreboot",
    "8 hours",
    false
   ],
   [
    "rad",
    "autoreboot",
    "12 hours",
    false
   ],
   [
    "rad",
    "autoreboot",
    "18 hours",
    true
   ],
   [
    "rad",
    "autoreboot",
    "24 hours",
    false
   ],
   [
    "rad",
    "autoreboot",
    "36 hours",
    false
   ]
  ]
 },
 "admins": {
  "title": "Device admin apps",
  "rows": [
   [
    "val",
    "No device admin apps",
    ""
   ]
  ]
 },
 "location": {
  "title": "Location",
  "rows": [
   [
    "tog",
    "Use location",
    "loc",
    true
   ],
   [
    "hdr",
    "Recent access"
   ],
   [
    "val",
    "Maps",
    "2 min ago"
   ],
   [
    "val",
    "Weather",
    "1 hr ago"
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "App location permissions",
    "1 of 4 apps",
    "perm_loc"
   ],
   [
    "nav",
    "Location services",
    "",
    "locsvc"
   ]
  ]
 },
 "locsvc": {
  "title": "Location services",
  "rows": [
   [
    "tog",
    "Wi-Fi scanning",
    "wscan",
    false
   ],
   [
    "tog",
    "Bluetooth scanning",
    "bscan",
    false
   ],
   [
    "tog",
    "Emergency location",
    "eloc",
    true
   ],
   [
    "tog",
    "Use network location",
    "netloc",
    false
   ]
  ]
 },
 "safety": {
  "title": "Safety and emergency",
  "rows": [
   [
    "nav",
    "Emergency SOS",
    "Off",
    "sos"
   ],
   [
    "nav",
    "Medical information",
    "",
    "medical"
   ],
   [
    "nav",
    "Emergency contacts",
    "None",
    "econtacts"
   ],
   [
    "nav",
    "Emergency alerts",
    "",
    "alerts"
   ],
   [
    "tog",
    "Emergency location",
    "eloc",
    true
   ]
  ]
 },
 "sos": {
  "title": "Emergency SOS",
  "rows": [
   [
    "tog",
    "Use Emergency SOS",
    "soson",
    false
   ],
   [
    "val",
    "Trigger",
    "Press power 5 times"
   ],
   [
    "tog",
    "Play alarm sound",
    "sosalarm",
    true
   ],
   [
    "tog",
    "Share location",
    "sosloc",
    true
   ]
  ]
 },
 "medical": {
  "title": "Medical information",
  "rows": [
   [
    "val",
    "Name",
    ""
   ],
   [
    "val",
    "Blood type",
    ""
   ],
   [
    "val",
    "Allergies",
    ""
   ],
   [
    "val",
    "Medications",
    ""
   ],
   [
    "tog",
    "Show on lock screen",
    "medlock",
    true
   ]
  ]
 },
 "econtacts": {
  "title": "Emergency contacts",
  "rows": [
   [
    "btn",
    "Add contact",
    false
   ]
  ]
 },
 "alerts": {
  "title": "Emergency alerts",
  "rows": [
   [
    "tog",
    "Allow alerts",
    "alerton",
    true
   ],
   [
    "tog",
    "Extreme threats",
    "al1",
    true
   ],
   [
    "tog",
    "Severe threats",
    "al2",
    true
   ],
   [
    "tog",
    "Missing child alerts",
    "al3",
    true
   ],
   [
    "tog",
    "Test alerts",
    "al4",
    false
   ],
   [
    "tog",
    "Vibration",
    "al5",
    true
   ]
  ]
 },
 "accounts": {
  "title": "Passwords and accounts",
  "rows": [
   [
    "nav",
    "Passwords",
    "Password vault",
    "passwords"
   ],
   [
    "nav",
    "Passkeys",
    "3",
    "passkeys"
   ],
   [
    "hdr",
    "Accounts"
   ],
   [
    "val",
    "Work mail",
    "Exchange"
   ],
   [
    "val",
    "Personal mail",
    "IMAP"
   ],
   [
    "btn",
    "Add account",
    false
   ],
   [
    "hdr",
    ""
   ],
   [
    "tog",
    "Sync app data automatically",
    "autosync",
    true
   ]
  ]
 },
 "passwords": {
  "title": "Passwords",
  "rows": [
   [
    "rad",
    "pwsvc",
    "Password vault",
    true
   ],
   [
    "rad",
    "pwsvc",
    "None",
    false
   ],
   [
    "tog",
    "Autofill",
    "autofill",
    true
   ]
  ]
 },
 "passkeys": {
  "title": "Passkeys",
  "rows": [
   [
    "val",
    "github.com",
    ""
   ],
   [
    "val",
    "example.com",
    ""
   ],
   [
    "val",
    "mail.example.com",
    ""
   ]
  ]
 },
 "modes": {
  "title": "Modes",
  "rows": [
   [
    "nav",
    "Do not disturb",
    "Off",
    "dnd"
   ],
   [
    "nav",
    "Bedtime",
    "10:30 pm to 7:00 am",
    "bedtime"
   ],
   [
    "nav",
    "Driving",
    "Off",
    "driving"
   ],
   [
    "nav",
    "Focus",
    "Off",
    "focus"
   ],
   [
    "btn",
    "Create a mode",
    false
   ]
  ]
 },
 "bedtime": {
  "title": "Bedtime",
  "rows": [
   [
    "tog",
    "Use Bedtime",
    "bedon",
    false
   ],
   [
    "val",
    "Start",
    "22:30"
   ],
   [
    "val",
    "End",
    "07:00"
   ],
   [
    "tog",
    "Greyscale",
    "grey",
    true
   ],
   [
    "tog",
    "Dim wallpaper",
    "dimwp",
    true
   ],
   [
    "tog",
    "Silence notifications",
    "bedsilence",
    true
   ]
  ]
 },
 "driving": {
  "title": "Driving",
  "rows": [
   [
    "tog",
    "Use Driving",
    "driveon",
    false
   ],
   [
    "tog",
    "Turn on when connected to car",
    "drivecar",
    true
   ],
   [
    "tog",
    "Auto-reply to texts",
    "drivereply",
    false
   ]
  ]
 },
 "focus": {
  "title": "Focus",
  "rows": [
   [
    "tog",
    "Use Focus",
    "focuson",
    false
   ],
   [
    "btn",
    "Choose distracting apps",
    false
   ],
   [
    "nav",
    "Schedule",
    "None",
    "focussched"
   ]
  ]
 },
 "focussched": {
  "title": "Schedule",
  "rows": [
   [
    "rad",
    "focussched",
    "None",
    true
   ],
   [
    "rad",
    "focussched",
    "Weekdays 9 to 5",
    false
   ],
   [
    "rad",
    "focussched",
    "Custom",
    false
   ]
  ]
 },
 "desktop": {
  "title": "Desktop mode",
  "rows": [
   [
    "tog",
    "Start when a display is connected",
    "dexauto",
    true
   ],
   [
    "nav",
    "Resolution",
    "Auto",
    "dexres"
   ],
   [
    "tog",
    "Use phone as touchpad",
    "dextouch",
    true
   ],
   [
    "tog",
    "Keep phone screen on",
    "dexscreen",
    false
   ],
   [
    "val",
    "Connected display",
    "None"
   ]
  ]
 },
 "dexres": {
  "title": "Resolution",
  "rows": [
   [
    "rad",
    "dexres",
    "Auto",
    true
   ],
   [
    "rad",
    "dexres",
    "1920 × 1080",
    false
   ],
   [
    "rad",
    "dexres",
    "2560 × 1440",
    false
   ],
   [
    "rad",
    "dexres",
    "1280 × 720",
    false
   ]
  ]
 },
 "system": {
  "title": "System",
  "rows": [
   [
    "nav",
    "Languages",
    "English (UK)",
    "lang"
   ],
   [
    "nav",
    "Keyboard",
    "Wild OS keyboard",
    "keyboard"
   ],
   [
    "nav",
    "Gestures",
    "",
    "gestures"
   ],
   [
    "nav",
    "Date and time",
    "",
    "datetime"
   ],
   [
    "nav",
    "Navigation mode",
    "Gestures",
    "navmode"
   ],
   [
    "hdr",
    ""
   ],
   [
    "nav",
    "Backup",
    "Off",
    "backup"
   ],
   [
    "nav",
    "Updates",
    "Up to date",
    "updates"
   ],
   [
    "nav",
    "Multiple users",
    "You",
    "users"
   ],
   [
    "nav",
    "Reset options",
    "",
    "reset"
   ],
   [
    "nav",
    "Developer options",
    "Off",
    "dev"
   ]
  ]
 },
 "lang": {
  "title": "Languages",
  "rows": [
   [
    "rad",
    "lang",
    "English (UK)",
    true
   ],
   [
    "rad",
    "lang",
    "English (US)",
    false
   ],
   [
    "rad",
    "lang",
    "Deutsch",
    false
   ],
   [
    "rad",
    "lang",
    "Español",
    false
   ],
   [
    "rad",
    "lang",
    "Français",
    false
   ],
   [
    "rad",
    "lang",
    "Italiano",
    false
   ],
   [
    "rad",
    "lang",
    "Nederlands",
    false
   ],
   [
    "rad",
    "lang",
    "Polski",
    false
   ],
   [
    "rad",
    "lang",
    "Português",
    false
   ],
   [
    "nav",
    "Regional preferences",
    "",
    "region"
   ]
  ]
 },
 "region": {
  "title": "Regional preferences",
  "rows": [
   [
    "nav",
    "Temperature",
    "Celsius",
    "temp"
   ],
   [
    "nav",
    "First day of week",
    "Monday",
    "fdow"
   ],
   [
    "nav",
    "Numbers",
    "1,234.5",
    "numbers"
   ]
  ]
 },
 "temp": {
  "title": "Temperature",
  "rows": [
   [
    "rad",
    "temp",
    "Celsius",
    true
   ],
   [
    "rad",
    "temp",
    "Fahrenheit",
    false
   ]
  ]
 },
 "fdow": {
  "title": "First day of week",
  "rows": [
   [
    "rad",
    "fdow",
    "Monday",
    true
   ],
   [
    "rad",
    "fdow",
    "Sunday",
    false
   ],
   [
    "rad",
    "fdow",
    "Saturday",
    false
   ]
  ]
 },
 "numbers": {
  "title": "Numbers",
  "rows": [
   [
    "rad",
    "numbers",
    "1,234.5",
    true
   ],
   [
    "rad",
    "numbers",
    "1.234,5",
    false
   ],
   [
    "rad",
    "numbers",
    "1 234,5",
    false
   ]
  ]
 },
 "keyboard": {
  "title": "Keyboard",
  "rows": [
   [
    "tog",
    "Key vibration",
    "kvib",
    true
   ],
   [
    "tog",
    "Key sound",
    "ksound",
    false
   ],
   [
    "tog",
    "Key popup",
    "kpop",
    true
   ],
   [
    "tog",
    "Autocorrect",
    "autocorrect",
    true
   ],
   [
    "tog",
    "Suggestions",
    "suggest",
    true
   ],
   [
    "tog",
    "Swipe typing",
    "swipe",
    true
   ],
   [
    "tog",
    "Learn new words",
    "learn",
    true
   ],
   [
    "btn",
    "Clear learnt words",
    true
   ]
  ]
 },
 "gestures": {
  "title": "Gestures",
  "rows": [
   [
    "tog",
    "Double press power for camera",
    "dblcam",
    true
   ],
   [
    "tog",
    "Flip to silence",
    "flip",
    false
   ],
   [
    "tog",
    "Lift to check phone",
    "lift",
    false
   ],
   [
    "tog",
    "Swipe for notifications on fingerprint",
    "fpswipe",
    false
   ],
   [
    "tog",
    "Camera with volume key",
    "volcam",
    true
   ]
  ]
 },
 "navmode": {
  "title": "Navigation mode",
  "rows": [
   [
    "rad",
    "navmode",
    "Gestures",
    true
   ],
   [
    "rad",
    "navmode",
    "3-button",
    false
   ],
   [
    "sld",
    "Back sensitivity",
    "backsens",
    50
   ]
  ]
 },
 "datetime": {
  "title": "Date and time",
  "rows": [
   [
    "tog",
    "Set time automatically",
    "autotime",
    true
   ],
   [
    "tog",
    "Set time zone automatically",
    "autotz",
    true
   ],
   [
    "val",
    "Time zone",
    "GMT+00:00"
   ],
   [
    "tog",
    "Use 24-hour format",
    "h24",
    true
   ]
  ]
 },
 "backup": {
  "title": "Backup",
  "rows": [
   [
    "tog",
    "Back up to your own drive",
    "bkon",
    false
   ],
   [
    "nav",
    "Back up to",
    "Not set",
    "bkdest"
   ],
   [
    "val",
    "Last backup",
    "Never"
   ],
   [
    "btn",
    "Back up now",
    false
   ]
  ]
 },
 "bkdest": {
  "title": "Back up to",
  "rows": [
   [
    "rad",
    "bkdest",
    "USB drive",
    false
   ],
   [
    "rad",
    "bkdest",
    "Wild OS PC",
    false
   ],
   [
    "rad",
    "bkdest",
    "Network folder",
    false
   ],
   [
    "rad",
    "bkdest",
    "Not set",
    true
   ]
  ]
 },
 "updates": {
  "title": "Updates",
  "rows": [
   [
    "val",
    "Wild OS",
    "Up to date"
   ],
   [
    "val",
    "Last checked",
    "Today 03:12"
   ],
   [
    "btn",
    "Check for updates",
    false
   ],
   [
    "hdr",
    ""
   ],
   [
    "tog",
    "Install overnight while charging",
    "upnight",
    true
   ],
   [
    "tog",
    "Download on mobile data",
    "upmobile",
    false
   ],
   [
    "nav",
    "Release channel",
    "Stable",
    "channel"
   ]
  ]
 },
 "channel": {
  "title": "Release channel",
  "rows": [
   [
    "rad",
    "channel",
    "Stable",
    true
   ],
   [
    "rad",
    "channel",
    "Beta",
    false
   ],
   [
    "rad",
    "channel",
    "Alpha",
    false
   ]
  ]
 },
 "users": {
  "title": "Multiple users",
  "rows": [
   [
    "tog",
    "Allow multiple users",
    "multiuser",
    false
   ],
   [
    "val",
    "You",
    "Owner"
   ],
   [
    "btn",
    "Add guest",
    false
   ],
   [
    "btn",
    "Add user",
    false
   ]
  ]
 },
 "reset": {
  "title": "Reset options",
  "rows": [
   [
    "btn",
    "Reset Wi-Fi, mobile and Bluetooth",
    false
   ],
   [
    "btn",
    "Reset app preferences",
    false
   ],
   [
    "btn",
    "Erase all data",
    true
   ]
  ]
 },
 "dev": {
  "title": "Developer options",
  "rows": [
   [
    "tog",
    "Use developer options",
    "devon",
    false
   ],
   [
    "hdr",
    "Debugging"
   ],
   [
    "tog",
    "SSH server",
    "ssh",
    false
   ],
   [
    "tog",
    "Administrator access (sudo)",
    "sudo",
    false
   ],
   [
    "tog",
    "USB debugging",
    "adb",
    false
   ],
   [
    "tog",
    "Show taps",
    "taps",
    false
   ],
   [
    "tog",
    "Pointer location",
    "ptr",
    false
   ],
   [
    "tog",
    "Show layout bounds",
    "bounds",
    false
   ],
   [
    "hdr",
    "Drawing"
   ],
   [
    "nav",
    "Animation scale",
    "1×",
    "animscale"
   ],
   [
    "tog",
    "Show frame rate",
    "fps",
    false
   ],
   [
    "hdr",
    "Apps"
   ],
   [
    "tog",
    "Keep apps awake while charging",
    "stayawake",
    false
   ]
  ]
 },
 "animscale": {
  "title": "Animation scale",
  "rows": [
   [
    "rad",
    "animscale",
    "Off",
    false
   ],
   [
    "rad",
    "animscale",
    "0.5×",
    false
   ],
   [
    "rad",
    "animscale",
    "1×",
    true
   ],
   [
    "rad",
    "animscale",
    "1.5×",
    false
   ],
   [
    "rad",
    "animscale",
    "2×",
    false
   ]
  ]
 },
 "about": {
  "title": "About phone",
  "rows": [
   [
    "val",
    "Device name",
    "Wild OS phone"
   ],
   [
    "val",
    "Phone number",
    "+44 7700 900123"
   ],
   [
    "hdr",
    "Device"
   ],
   [
    "val",
    "Model",
    "OnePlus 6T"
   ],
   [
    "val",
    "Wild OS",
    "1.0"
   ],
   [
    "val",
    "Security update",
    "1 November 2026"
   ],
   [
    "val",
    "Kernel",
    "6.12"
   ],
   [
    "val",
    "Build",
    "WOS.261101"
   ],
   [
    "hdr",
    "Network"
   ],
   [
    "val",
    "IP address",
    "192.168.1.42"
   ],
   [
    "val",
    "Wi-Fi MAC",
    "3a:7f:c2:91:0e:5d"
   ],
   [
    "val",
    "Bluetooth address",
    "a4:50:46:12:8b:e1"
   ],
   [
    "val",
    "IMEI",
    "35 000000 000000 0"
   ],
   [
    "hdr",
    ""
   ],
   [
    "val",
    "Up time",
    "3 days, 4 hours"
   ],
   [
    "nav",
    "Legal information",
    "",
    "legal"
   ]
  ]
 },
 "legal": {
  "title": "Legal information",
  "rows": [
   [
    "btn",
    "Open-source licences",
    false
   ],
   [
    "btn",
    "Wild OS licence",
    false
   ]
  ]
 },
 "wallpaper": {
  "title": "Wallpaper and style",
  "rows": [
   [
    "link",
    "Open Wallpaper and style",
    "",
    "Style.dc.html"
   ]
  ]
 }
};
