#!/bin/sh
# Maps closed from Recent apps must end cleanly. It aborted on every close
# (2026-11-27): its map item freed the draw context's framebuffers from the
# GUI thread, and Qt aborts a makeCurrent from a thread other than the
# context's own (drape's render thread).
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
pkill -x wild-maps
sleep 1
t=$(mark)
launch org.wildos.Maps
wait_state "$t" 'app=org.wildos.Maps' 15 >/dev/null || inconclusive "Maps did not come up"
# Long enough for the engine to draw: a close before the first frame skips
# the path that crashed.
sleep 8
pid=$(pgrep -x wild-maps | head -1)
[ -n "$pid" ] || inconclusive "no wild-maps process"

t=$(mark)
touch_ swipehold 540 2390 540 1600 300 700
wait_state "$t" 'panel=recents' 4 >/dev/null || inconclusive "Recent apps did not open: $(state_now)"
sleep 1
# The card is in the middle of the screen; a fling up closes it.
touch_ swipe 540 1300 540 150 150
for _ in 1 2 3 4 5 6 7 8 9 10; do
    kill -0 "$pid" 2>/dev/null || break
    sleep 1
done
kill -0 "$pid" 2>/dev/null && fail "Maps was still running 10 s after it was closed"
sleep 3
# Out of Recent apps, which stays up while other apps are open.
touch_ tap 540 200
core=$(coredumpctl list --no-pager -q --since "@$t" 2>/dev/null | grep -c wild-maps)
[ "$core" -eq 0 ] || fail "Maps crashed as it closed ($(coredumpctl info --no-pager "$pid" 2>/dev/null | grep -m1 Signal | sed 's/^ *//'))"
pass "Maps closed from Recent apps without a crash"
