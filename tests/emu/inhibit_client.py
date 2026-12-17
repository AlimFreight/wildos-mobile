#!/usr/bin/env python3
"""A small app that keeps the screen on, for tests/emu/inhibit.py.

    inhibit_client.py portal|screensaver

Asks through xdg-desktop-portal's Inhibit (idle) or org.freedesktop.ScreenSaver
and then waits; quitting (or being killed) lets go, as an app does.
"""

import sys

from gi.repository import Gio, GLib

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
if sys.argv[1] == "portal":
    reply = bus.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                          "org.freedesktop.portal.Inhibit", "Inhibit",
                          GLib.Variant("(sua{sv})", ("", 8, {"reason": GLib.Variant("s", "Navigating")})),
                          None, Gio.DBusCallFlags.NONE, -1, None)
else:
    reply = bus.call_sync("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
                          "org.freedesktop.ScreenSaver", "Inhibit",
                          GLib.Variant("(ss)", ("org.wildos.InhibitTest", "Playing a video")),
                          None, Gio.DBusCallFlags.NONE, -1, None)
print("held", reply.unpack(), flush=True)
GLib.MainLoop().run()
