#!/bin/sh
# Screen recording the way a person does it: the Record tile on the second
# page of the pulldown starts it, the red chip in the status bar stops it,
# and the video is saved. Read from the shell's wild.shell.record lines.
. "$(dirname "$0")/lib.sh"
set -u

record_log() { journalctl _COMM=wild-shell --since "@$1" -o cat --no-pager 2>/dev/null | grep 'wild.shell.record'; }
wait_record() {
    for _ in $(seq 1 $(($3 * 4))); do
        record_log "$1" | grep -q "$2" && return 0
        sleep 0.25
    done
    return 1
}

unlock || inconclusive "the phone did not unlock"
pgrep -x wild-screenrec >/dev/null && inconclusive "a recording was already running"
# The unlock still settling takes the pull down.
sleep 1.5

t=$(mark)
touch_ swipe 900 5 900 1500 250
wait_state "$t" 'panel=(controls|shade)' 4 >/dev/null || inconclusive "the pulldown did not open: $(state_now)"
# Settled before the page swipe, or the swipe is lost and the tap lands
# on the first page (the Torch).
sleep 2
touch_ swipe 900 700 150 700 250
sleep 2
t=$(mark)
# Record, the second page's bottom right tile.
touch_ tap 776 598
wait_record "$t" 'recording to' 8 || fail "the Record tile did not start a recording"
pgrep -x wild-screenrec >/dev/null || fail "no recorder running after the tile"

# Something to record, then out of the pulldown.
sleep 2
touch_ swipe 540 2390 540 1000 250
sleep 3
t=$(mark)
touch_ tap 152 72
wait_record "$t" 'saved' 8 || {
    pkill -INT -x wild-screenrec
    fail "the red chip did not stop the recording: $(record_log "$t" | tail -1)"
}
file=$(record_log "$t" | sed -n 's/.*saved //p' | tail -1)
[ -s "$file" ] || fail "the saved recording is missing or empty: $file"
[ -n "${KEEP:-}" ] || rm -f "$file"
pass "the tile started a recording, the chip stopped it, the video was saved"
