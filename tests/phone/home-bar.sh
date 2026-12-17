#!/bin/sh
# The home bar over an app: a swipe up goes home, a swipe up that pauses
# opens Recent apps, a tap on empty Recent apps goes home, a tap on the bar
# goes home. Read from the
# shell's own state lines, not from a screenshot.
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
launch org.wildos.Calculator
t=$(mark)
wait_state "$t" 'app=org.wildos.Calculator' 10 >/dev/null || inconclusive "Calculator did not come up"

t=$(mark)
touch_ swipe 540 2390 540 1400 300
wait_state "$t" 'home=true .*panel=none' 4 >/dev/null || fail "swipe up from an app did not go home: $(state_now)"

launch org.wildos.Calculator
t=$(mark)
wait_state "$t" 'home=false .*app=org.wildos.Calculator' 10 >/dev/null || inconclusive "Calculator did not come back"

t=$(mark)
touch_ swipehold 540 2390 540 1600 300 700
wait_state "$t" 'panel=recents' 4 >/dev/null || fail "swipe up and pause did not open Recent apps: $(state_now)"

# Empty space at the top of Recent apps goes home.
t=$(mark)
touch_ tap 540 200
wait_state "$t" 'panel=none' 4 >/dev/null || fail "a tap on empty Recent apps did not close it: $(state_now)"

# A tap on the bar goes home. It was read as a swipe too short to count,
# and the app sprang back with home flashing behind it (2026-11-27).
launch org.wildos.Calculator
t=$(mark)
wait_state "$t" 'home=false .*app=org.wildos.Calculator' 10 >/dev/null || inconclusive "Calculator did not come back"
sleep 1
t=$(mark)
touch_ tap 540 2390
wait_state "$t" 'home=true .*panel=none' 4 >/dev/null || fail "a tap on the home bar did not go home: $(state_now)"

pass "home bar: swipe home, pause for Recent apps, tap out, tap home"
