#!/usr/bin/env python3
"""A stand-in for fprintd and the fingerprint bridge, for
tests/emu/fingerprint.py. In a folder of its own, out of tests/emu/*.py,
which tools/emu.sh test runs one by one.

The emulator has no fingerprint sensor, so the shell and Settings show no
fingerprint screens there. This owns net.reactivated.Fprint on the system
bus with one device that answers what wild-shell and wild-settings ask of
fprintd (GetDevices, Claim, Release, VerifyStart/Stop, EnrollStart/Stop,
ListEnrolledFingers, DeleteEnrolledFinger), and writes the bridge's
/run/wildos-fp-ui/state.json with the Pixel 6's sensor (540, 1769, r 113
on 1080 x 2400). Never part of a package.

A touch is made by the test, on the device's org.wildos.FakeFprint
interface:

    Touch("match" | "nomatch" | "short" | "lockout")   while verifying
    Touch("pass" | "short" | "duplicate")              while enrolling
    Arm("enroll" | "auth" | "idle")    state.json's op without a client
    SetEnrolled(user, [fingers])

Run as root in the guest (with tests/emu/fingerprint/fake-fprintd.conf in
/etc/dbus-1/system.d); one enrollment takes ENROLL_TOUCHES touches.
"""

import json
import os
import sys

from gi.repository import Gio, GLib

NAME = "net.reactivated.Fprint"
MANAGER = "/net/reactivated/Fprint/Manager"
DEVICE = "/net/reactivated/Fprint/Device/0"
UI_DIR = "/run/wildos-fp-ui"
STORE = "/run/fake-fprintd.json"
ENROLL_TOUCHES = 12

XML = """
<node>
  <interface name="net.reactivated.Fprint.Manager">
    <method name="GetDevices"><arg type="ao" direction="out"/></method>
    <method name="GetDefaultDevice"><arg type="o" direction="out"/></method>
  </interface>
  <interface name="net.reactivated.Fprint.Device">
    <method name="ListEnrolledFingers"><arg type="s" direction="in"/><arg type="as" direction="out"/></method>
    <method name="DeleteEnrolledFingers"><arg type="s" direction="in"/></method>
    <method name="DeleteEnrolledFingers2"/>
    <method name="DeleteEnrolledFinger"><arg type="s" direction="in"/></method>
    <method name="Claim"><arg type="s" direction="in"/></method>
    <method name="Release"/>
    <method name="VerifyStart"><arg type="s" direction="in"/></method>
    <method name="VerifyStop"/>
    <method name="EnrollStart"><arg type="s" direction="in"/></method>
    <method name="EnrollStop"/>
    <signal name="VerifyFingerSelected"><arg type="s"/></signal>
    <signal name="VerifyStatus"><arg type="s"/><arg type="b"/></signal>
    <signal name="EnrollStatus"><arg type="s"/><arg type="b"/></signal>
    <property name="name" type="s" access="read"/>
    <property name="num-enroll-stages" type="i" access="read"/>
    <property name="scan-type" type="s" access="read"/>
    <property name="finger-present" type="b" access="read"/>
    <property name="finger-needed" type="b" access="read"/>
  </interface>
  <interface name="org.wildos.FakeFprint">
    <method name="Touch"><arg type="s" direction="in"/></method>
    <method name="Arm"><arg type="s" direction="in"/></method>
    <method name="SetEnrolled"><arg type="s" direction="in"/><arg type="as" direction="in"/></method>
    <method name="Status"><arg type="s" direction="out"/></method>
  </interface>
</node>
"""


class Fake:
    def __init__(self):
        self.conn = None
        self.enrolled = {}
        if os.path.exists(STORE):
            self.enrolled = json.load(open(STORE))
        self.claimer = None      # (bus name, user)
        self.action = None       # verify, enroll
        self.enroll_finger = ""
        self.remaining = 0
        self.armed = "idle"
        self.last = "none"
        self.log = []
        self.write_state()

    def save(self):
        json.dump(self.enrolled, open(STORE, "w"))

    def write_state(self):
        os.makedirs(UI_DIR + "/inhibit", exist_ok=True)
        os.chmod(UI_DIR, 0o755)
        os.chmod(UI_DIR + "/inhibit", 0o1777)
        op = {"verify": "auth", "enroll": "enroll"}.get(self.action, self.armed)
        state = {"op": op, "finger": False, "x": 540, "y": 1769, "r": 113, "w": 1080, "h": 2400,
                 "seq": len(self.log), "acquired": 0, "remaining": self.remaining, "error": 0,
                 "last": self.last, "contact": False}
        tmp = UI_DIR + "/state.json.tmp"
        with open(tmp, "w") as f:
            json.dump(state, f)
        os.chmod(tmp, 0o644)
        os.replace(tmp, UI_DIR + "/state.json")

    def signal(self, name, result, done):
        self.conn.emit_signal(None, DEVICE, "net.reactivated.Fprint.Device", name,
                              GLib.Variant("(sb)", (result, done)))

    def user_of(self, sender):
        uid = self.conn.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                  "GetConnectionUnixUser", GLib.Variant("(s)", (sender,)),
                                  GLib.VariantType("(u)"), Gio.DBusCallFlags.NONE, -1, None).unpack()[0]
        import pwd
        return pwd.getpwuid(uid).pw_name

    def method(self, conn, sender, path, iface, name, params, inv):
        args = params.unpack()
        self.log.append(f"{name}{args}")
        print(f"fake-fprintd: {sender} {name} {args}", flush=True)
        err = lambda e, m: inv.return_dbus_error("net.reactivated.Fprint.Error." + e, m)
        ok = lambda v=None: inv.return_value(v)

        if iface == "net.reactivated.Fprint.Manager":
            if name == "GetDevices":
                return ok(GLib.Variant("(ao)", ([DEVICE],)))
            return ok(GLib.Variant("(o)", (DEVICE,)))

        if iface == "org.wildos.FakeFprint":
            if name == "Status":
                return ok(GLib.Variant("(s)", (json.dumps({"action": self.action, "claimed": bool(self.claimer),
                                                            "enrolled": self.enrolled, "log": self.log[-30:]}),)))
            if name == "Arm":
                self.armed = args[0]
                self.write_state()
                return ok()
            if name == "SetEnrolled":
                self.enrolled[args[0]] = list(args[1])
                self.save()
                return ok()
            return self.touch(args[0], inv)

        user = self.claimer[1] if self.claimer else self.user_of(sender)
        if name == "ListEnrolledFingers":
            who = args[0] or self.user_of(sender)
            fingers = self.enrolled.get(who, [])
            if not fingers:
                return err("NoEnrolledPrints", "No prints enrolled")
            return ok(GLib.Variant("(as)", (fingers,)))
        if name == "Claim":
            if self.claimer:
                return err("AlreadyInUse", "Device was already claimed")
            self.claimer = (sender, args[0] or self.user_of(sender))
            return ok()
        if not self.claimer or self.claimer[0] != sender:
            return err("ClaimDevice", "Device was not claimed before use")
        if name == "Release":
            self.claimer = None
            self.action = None
            self.write_state()
            return ok()
        if name == "VerifyStart":
            if not self.enrolled.get(user):
                return err("NoEnrolledPrints", "No prints enrolled")
            if self.action:
                return err("AlreadyInUse", "Verification already in progress")
            self.action = "verify"
            self.write_state()
            return ok()
        if name == "EnrollStart":
            if self.action:
                return err("AlreadyInUse", "Enrollment already in progress")
            self.action = "enroll"
            self.enroll_finger = args[0]
            self.remaining = 0
            self.write_state()
            return ok()
        if name in ("VerifyStop", "EnrollStop"):
            self.action = None
            self.remaining = 0
            self.write_state()
            return ok()
        if name == "DeleteEnrolledFinger":
            fingers = self.enrolled.get(user, [])
            if args[0] not in fingers:
                return err("NoEnrolledPrints", "No such print")
            fingers.remove(args[0])
            self.save()
            return ok()
        if name in ("DeleteEnrolledFingers", "DeleteEnrolledFingers2"):
            self.enrolled[user] = []
            self.save()
            return ok()
        return err("Internal", "not faked: " + name)

    def touch(self, kind, inv):
        if self.action == "verify":
            result = {"match": "verify-match", "nomatch": "verify-no-match",
                      "short": "verify-swipe-too-short", "lockout": "verify-unknown-error"}[kind]
            self.last = {"match": "match", "nomatch": "nomatch", "lockout": "lockout"}.get(kind, self.last)
            self.write_state()
            # fprintd ends a verify after a match or no-match.
            self.signal("VerifyStatus", result, kind != "short")
        elif self.action == "enroll":
            if kind == "pass":
                if self.remaining == 0:
                    self.remaining = ENROLL_TOUCHES
                self.remaining -= 1
                self.write_state()
                if self.remaining > 0:
                    self.signal("EnrollStatus", "enroll-stage-passed", False)
                else:
                    self.enrolled.setdefault(self.claimer[1], []).append(self.enroll_finger)
                    self.save()
                    self.last = "enrolled"
                    self.write_state()
                    self.signal("EnrollStatus", "enroll-completed", True)
            elif kind == "short":
                self.signal("EnrollStatus", "enroll-swipe-too-short", False)
            elif kind == "duplicate":
                self.signal("EnrollStatus", "enroll-duplicate", True)
        else:
            return inv.return_dbus_error("org.wildos.FakeFprint.Idle", "nothing is listening for a finger")
        inv.return_value(None)

    def get_property(self, conn, sender, path, iface, name):
        return {"name": GLib.Variant("s", "Fake under-display sensor"),
                "num-enroll-stages": GLib.Variant("i", 20),
                "scan-type": GLib.Variant("s", "press"),
                "finger-present": GLib.Variant("b", False),
                "finger-needed": GLib.Variant("b", self.action is not None)}.get(name)

    def acquired(self, conn, name):
        self.conn = conn
        node = Gio.DBusNodeInfo.new_for_xml(XML)
        for iface in node.interfaces:
            path = MANAGER if iface.name.endswith(".Manager") else DEVICE
            conn.register_object(path, iface, self.method, self.get_property, None)
        print("fake-fprintd: ready", flush=True)

    def name_lost(self, conn, name):
        print("fake-fprintd: lost the bus name (is fprintd running, or the policy missing?)", flush=True)
        sys.exit(1)


def main():
    fake = Fake()
    bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
    # A client that goes away loses its claim, as with fprintd.
    def owner_changed(conn, sender, path, iface, signal, params):
        gone, old, new = params.unpack()
        if fake.claimer and fake.claimer[0] == gone and not new:
            fake.claimer = None
            fake.action = None
            fake.write_state()
    bus.signal_subscribe("org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged",
                         "/org/freedesktop/DBus", None, Gio.DBusSignalFlags.NONE, owner_changed)
    Gio.bus_own_name_on_connection(bus, NAME, Gio.BusNameOwnerFlags.NONE, fake.acquired, fake.name_lost)
    GLib.MainLoop().run()


if __name__ == "__main__":
    main()
