#!/bin/sh
# Screen recording must not slow the phone down. It did (2026-11-27:
# "slows down massively"): wf-recorder's copy cost the compositor 147 ms a
# frame. Turns the screen eight times over Calculator, first with nothing
# recording and then while recording as the shell does (wild-screenrec),
# and compares the frames each turn drew (the compositor logs them). Fails
# if recording costs over a fifth of them, or records below the screen's
# own resolution.
#
#   REC_ARGS="..." sh record-smooth.sh    measures wf-recorder instead
. "$(dirname "$0")/lib.sh"
set -u

turn() { randr --output DSI-1 --transform "$1"; }
turns() {
    for i in 1 2 3 4; do
        turn 90; sleep 1
        turn normal; sleep 1
    done
}
frames_since() {
    journalctl _COMM=wild-compositor --since "@$1" -o cat --no-pager 2>/dev/null |
        sed -n 's/^Turn done: .* \([0-9][0-9]*\) frames$/\1/p' |
        awk '{ s += $1; n++ } END { if (n) printf "%d %d\n", s / n, n; else print "0 0" }'
}

# What the shell runs (src/screenrecorder.cpp): wild-screenrec. REC_ARGS
# measures wf-recorder with those arguments instead, as the shell ran it
# up to 0.3.63.
unlock || inconclusive "the phone did not unlock"
trap 'turn normal 2>/dev/null; as_wild systemctl --user kill -s INT record-smooth 2>/dev/null; release_awake' EXIT
launch org.wildos.Calculator
t=$(mark)
wait_state "$t" 'app=org.wildos.Calculator' 10 >/dev/null || inconclusive "Calculator did not come up"
sleep 1

t=$(mark)
turns
sleep 1
set -- $(frames_since "$t")
base=$1 n=$2
[ "$n" -ge 6 ] || inconclusive "only $n turns logged without recording"

rm -f /tmp/record-smooth.mp4 /tmp/record-smooth.log
if [ -n "${REC_ARGS:-}" ]; then
    # shellcheck disable=SC2086 # one recorder argument per word
    eval "set -- wf-recorder $REC_ARGS -f /tmp/record-smooth.mp4"
else
    set -- wild-screenrec /tmp/record-smooth.mp4
fi
recorder=$1
as_wild systemd-run --user -q --collect --unit=record-smooth -E WAYLAND_DISPLAY=wayland-0 -p Nice=10     -p StandardOutput=file:/tmp/record-smooth.log -p StandardError=file:/tmp/record-smooth.log "$@"
sleep 2
pgrep -x "$recorder" >/dev/null || inconclusive "$recorder did not start: $(tail -2 /tmp/record-smooth.log)"
t=$(mark)
turns
sleep 1
set -- $(frames_since "$t")
rec=$1 n=$2
cpu=$(ps -o times= -C "$recorder" | head -1)
as_wild systemctl --user kill -s INT record-smooth
sleep 3
[ "$n" -ge 6 ] || inconclusive "only $n turns logged while recording"
[ -s /tmp/record-smooth.mp4 ] || fail "the recording was empty: $(tail -2 /tmp/record-smooth.log)"

# Full resolution, as Android records: the screen's own mode, not a
# scaled down copy.
if [ "$recorder" = wild-screenrec ]; then
    mode=$(randr | sed -n 's/^ *\([0-9]*x[0-9]*\) px.*current.*/\1/p' | head -1)
    size=$(grep -o '[0-9]*x[0-9]*,' /tmp/record-smooth.log | tr -d , | tail -1)
    [ -n "$mode" ] && [ "$size" = "$mode" ] || fail "recorded at ${size:-?}, the screen is ${mode:-?}"
fi
echo "frames per turn: $base without recording, $rec while recording; recorder CPU ${cpu}s; $(tail -1 /tmp/record-smooth.log)"
[ $((rec * 5)) -ge $((base * 4)) ] || fail "recording cut a turn from $base frames to $rec"
pass "recording kept turns at $rec of $base frames"
