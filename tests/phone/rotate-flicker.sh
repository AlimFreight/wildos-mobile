#!/bin/sh
# A phone laid flat flicks its orientation back and forth faster than a turn
# takes, and the screen stuck half turned (2026-11-26: every turn that
# evening ran past the compositor's watchdog). The cause (2026-11-27): a
# frame asked for from a GLib timer waited for the next input or client
# request, so over an app that was not drawing a turn stopped part way.
# With Calculator in front, asks the compositor for turns as fast as a flat
# phone flicks, the way the shell does (wlr-output-management), three
# rounds, and fails on a turn that ran over with the screen on, or a screen
# left in the wrong orientation.
. "$(dirname "$0")/lib.sh"
set -u
command -v wlr-randr >/dev/null || inconclusive "wlr-randr is not installed"

turn() { randr --output DSI-1 --transform "$1"; }
transform() { randr | sed -n 's/^ *Transform: //p' | head -1; }

unlock || inconclusive "the phone did not unlock"
# However it ends, the screen is left upright.
trap 'turn normal 2>/dev/null; release_awake' EXIT

# An app that is not drawing, as the bug needed; home kept the loop busy.
launch org.wildos.Calculator
t=$(mark)
wait_state "$t" 'app=org.wildos.Calculator' 10 >/dev/null || inconclusive "Calculator did not come up"
sleep 1

t=$(mark)
for round in 1 2 3; do
    for i in 1 2 3 4 5 6; do
        turn 90; sleep 0.15
        turn normal; sleep 0.2
    done
    turn 90; sleep 0.1
    turn 270; sleep 0.3
    turn normal
    sleep 2
done
sleep 1

log=$(journalctl _COMM=wild-compositor --since "@$t" -o cat --no-pager 2>/dev/null)
over=$(printf '%s\n' "$log" | grep -c 'ran over.*output on')
off=$(printf '%s\n' "$log" | grep -c 'ran over.*output off')
now=$(transform)
[ "$over" -eq 0 ] || fail "$over turn(s) ran over with the screen on"
# A screen that went off part way cannot draw the turn; that proves nothing.
[ "$off" -eq 0 ] || inconclusive "the screen went off during the turns"
[ "$now" = normal ] || fail "screen left at $now after turning back to normal"
pass "42 quick turns over an app, none ran over, upright at the end"
