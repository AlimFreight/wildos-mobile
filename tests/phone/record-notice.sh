#!/bin/sh
# The notice for a saved screen recording carries the camera icon and opens
# the video in Photos from its Open button. It had a blank icon and did nothing
# (2026-11-27). Clears the shade and makes its own recording first.
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
pkill -x wild-photos
# Old notices closed, so the new one is alone at the top of the shade.
for id in $(seq 1 300); do
    as_wild busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications \
        org.freedesktop.Notifications CloseNotification u "$id" >/dev/null 2>&1
done
# record-tile holds the screen on by the same pid file; ours goes first.
release_awake
KEEP=1 sh "$tools/record-tile.sh" >/dev/null || inconclusive "no recording was made"
unlock || inconclusive "the phone did not unlock after recording"
# Home first, so the pull down is not over an app.
touch_ swipe 540 2390 540 1200 200
sleep 2.5
latest=$(ls -t /home/wild/Videos/Screen\ recordings/*.mp4 2>/dev/null | head -1)
[ -n "$latest" ] || inconclusive "no screen recording to open"

t=$(mark)
touch_ swipe 300 5 300 1400 250
wait_state "$t" "panel=(controls|shade)" 3 >/dev/null || { sleep 1; t=$(mark); touch_ swipe 300 5 300 1400 250; }
wait_state "$t" "panel=(controls|shade)" 4 >/dev/null || inconclusive "the pulldown did not open: $(state_now)"
sleep 1.5
# The notice opens in place on a tap, with its Open button under the text.
touch_ tap 540 1728
sleep 1.2
t=$(mark)
touch_ tap 288 1924
for _ in $(seq 1 40); do
    pgrep -x wild-photos >/dev/null && break
    sleep 0.25
done
pgrep -x wild-photos >/dev/null || fail "tapping the notice did not open Photos: $(state_now)"
args=$(tr '\0' ' ' < "/proc/$(pgrep -x wild-photos | head -1)/cmdline")
case "$args" in
    *"$(basename "$latest")"*) ;;
    *) fail "Photos opened without the recording: $args" ;;
esac
sleep 4
[ -n "${SHOT:-}" ] && python3 "$tools/keys.py" power+voldown
pass "the notice opened $(basename "$latest") in Photos"
