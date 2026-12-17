#!/bin/sh
# The pull-down's Camera and Microphone switches hold below the apps
# (wildos-mobile-base: wild-privacy-guard, 71-wildos-camera.rules,
# WirePlumber's wildos/privacy.lua). Off: no app opens a camera node, an
# app already holding one is stopped, and the default source is muted and
# stays muted when an app unmutes it. On: all of it comes back.
. "$(dirname "$0")/lib.sh"
conf=/home/wild/.config/wildos/shell.conf
cp "$conf" /tmp/privacy-test.conf
restore() { cp /tmp/privacy-test.conf "$conf"; chown wild:wild "$conf"; release_awake; }
trap restore EXIT

# Sets [privacy] KEY to VALUE the way QSettings saves: a new file renamed
# over the old one.
set_switch() {
    python3 - "$conf" "$1" "$2" <<'PY'
import os, sys
path, key, value = sys.argv[1:]
lines = open(path).read().splitlines() if os.path.exists(path) else []
out, section, done = [], "", False
for line in lines:
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        if section == "privacy" and not done:
            out.append("%s=%s" % (key, value)); done = True
        section = s[1:-1]
    elif section == "privacy" and s.split("=", 1)[0] == key:
        line = "%s=%s" % (key, value); done = True
    out.append(line)
if not done:
    if section != "privacy":
        out.append("[privacy]")
    out.append("%s=%s" % (key, value))
open(path + ".test", "w").write("\n".join(out) + "\n")
os.replace(path + ".test", path)
PY
    chown wild:wild "$conf"
    sleep 2
}

fail=0
check() { if eval "$2"; then echo "ok: $1"; else echo "not ok: $1"; fail=1; fi; }

cam=$(/usr/lib/wildos-mobile/wild-privacy-guard status | sed -n 's/^camera nodes: \(\/dev\/video[0-9]*\).*/\1/p')
can_open() { as_wild python3 -c "import os,sys; os.close(os.open(sys.argv[1], os.O_RDWR))" "$cam" 2>/dev/null; }
# The node's own mute, which is what the guard sets. wpctl get-volume shows
# the ALSA route instead, which stays unmuted, so it cannot tell.
muted() {
    as_wild pw-dump 2>/dev/null | python3 -c '
import json, sys
for o in json.load(sys.stdin):
    p = (o.get("info") or {}).get("props") or {}
    if p.get("media.class") == "Audio/Source" and p.get("node.name", "").startswith("alsa_input"):
        for pr in o["info"]["params"].get("Props", []):
            if "mute" in pr:
                sys.exit(0 if pr["mute"] else 1)
sys.exit(1)'
}
# What an app actually hears: two seconds from the default source, silent
# means every sample after the first third is zero.
silent() {
    as_wild sh -c 'timeout 3 pw-record --rate 48000 --channels 1 --format s16 /tmp/privacy-rec.wav' >/dev/null 2>&1
    python3 -c '
import array, sys, wave
w = wave.open("/tmp/privacy-rec.wav")
a = array.array("h", w.readframes(w.getnframes()))
a = a[len(a) // 3:]
sys.exit(0 if a and max(map(abs, a)) == 0 else 1)'
}

systemctl is-active -q wildos-privacy-camera.service || { echo "FAIL wildos-privacy-camera.service is not running"; exit 1; }
as_wild systemctl --user is-active -q wild-privacy-microphone.service || { echo "FAIL wild-privacy-microphone.service is not running"; exit 1; }

set_switch camera true
set_switch microphone true
as_wild wpctl set-mute @DEFAULT_AUDIO_SOURCE@ 0 >/dev/null 2>&1
if [ -n "$cam" ]; then
    check "camera on: $cam opens" can_open
    # An app that holds the camera when it is switched off is stopped.
    as_wild python3 -c "import os,sys,time; fd=os.open(sys.argv[1], os.O_RDWR); time.sleep(60)" "$cam" &
    sleep 1
    holder=$(pgrep -u wild -f "time.sleep\(60\)" | head -1)
else
    echo "no camera node: camera checks skipped"
fi
check "microphone on: default source not muted" "! muted"

set_switch camera false
set_switch microphone false
sleep 3
if [ -n "$cam" ]; then
    check "camera off: $cam is root's" "[ \"\$(stat -c %U $cam)\" = root ]"
    check "camera off: $cam does not open" "! can_open"
    check "camera off: the app holding it was stopped" "[ -z \"$holder\" ] || ! kill -0 $holder 2>/dev/null"
fi
check "microphone off: default source muted" muted
as_wild wpctl set-mute @DEFAULT_AUDIO_SOURCE@ 0 >/dev/null 2>&1
sleep 1
check "microphone off: an app cannot unmute it" muted
check "microphone off: a recording is silent" silent

set_switch camera true
set_switch microphone true
[ -n "$cam" ] && check "camera back on: $cam opens" can_open
check "microphone back on: not muted" "! muted"
check "microphone back on: a recording hears the room" "! silent"

[ "$fail" = 0 ] && echo "PASS privacy switches hold below the apps" && exit 0
echo "FAIL privacy switches"
exit 1
