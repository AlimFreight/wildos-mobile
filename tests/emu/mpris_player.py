#!/usr/bin/env python3
"""A media player that is always playing, for tests/emu/lock-power.py.

It owns org.mpris.MediaPlayer2.wildostest and answers the shell's Media
(GetAll on the Player interface) with PlaybackStatus Playing. No sound.
"""

from gi.repository import Gio, GLib

XML = """
<node>
  <interface name="org.mpris.MediaPlayer2">
    <property name="Identity" type="s" access="read"/>
  </interface>
  <interface name="org.mpris.MediaPlayer2.Player">
    <property name="PlaybackStatus" type="s" access="read"/>
    <property name="Metadata" type="a{sv}" access="read"/>
    <property name="CanControl" type="b" access="read"/>
  </interface>
</node>
"""

PROPS = {
    "Identity": GLib.Variant("s", "Test player"),
    "PlaybackStatus": GLib.Variant("s", "Playing"),
    "Metadata": GLib.Variant("a{sv}", {"xesam:title": GLib.Variant("s", "Test tone"),
                                       "mpris:trackid": GLib.Variant("o", "/org/wildos/test/1")}),
    "CanControl": GLib.Variant("b", True),
}


def get_property(conn, sender, path, iface, name):
    return PROPS.get(name)


def acquired(conn, name):
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    for iface in node.interfaces:
        conn.register_object("/org/mpris/MediaPlayer2", iface, None, get_property, None)


Gio.bus_own_name(Gio.BusType.SESSION, "org.mpris.MediaPlayer2.wildostest", Gio.BusNameOwnerFlags.NONE,
                 acquired, None, None)
GLib.MainLoop().run()
