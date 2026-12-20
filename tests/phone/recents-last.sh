#!/bin/sh
# Closing the only open app from Recent apps goes home. Its window stays
# until the app has quit, up to 2 s, and Recent apps was left showing an
# empty screen that did not always go home (2026-11-27).
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
# Every app window closed first, so the one launched here is the last.
t=$(mark)
as_wild systemctl --user stop "app-wild-*.scope" 2>/dev/null
pkill -x wild-contacts; pkill -x wild-settings; pkill -x wild-calculator
wait_state "$t" " windows=0 " 8 >/dev/null || inconclusive "windows still open after stopping every app: $(state_now)"

t=$(mark)
launch org.wildos.Calculator
wait_state "$t" 'app=org.wildos.Calculator' 15 >/dev/null || inconclusive "Calculator did not come up"
sleep 2

t=$(mark)
touch_ swipehold 540 2390 540 1600 300 700
wait_state "$t" 'panel=recents' 4 >/dev/null || inconclusive "Recent apps did not open: $(state_now)"
sleep 1
t=$(mark)
touch_ swipe 540 1300 540 150 150
# Home before the app has finished quitting: well inside the 2 s it is given.
wait_state "$t" 'home=true panel=none' 2 >/dev/null || fail "still not home 2 s after closing the last app: $(state_now)"
pass "closing the last app from Recent apps went straight home"
