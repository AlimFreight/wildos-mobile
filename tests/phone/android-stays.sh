#!/bin/sh
# Android keeps running while one of its apps is open. On 2026-11-27 an
# open F-Droid vanished from Recent apps: Android was stopped two seconds
# after a screenshot, with F-Droid back on screen from Recent apps.
. "$(dirname "$0")/lib.sh"
set -u

command -v waydroid >/dev/null || inconclusive "no Waydroid on this phone"
unlock || inconclusive "the phone did not unlock"
android() { as_wild systemctl --user is-active wildos-android.service 2>/dev/null; }

# From its icon on home (page one, third row), as a person opens it.
touch_ swipe 540 2390 540 1200 200
sleep 2
t=$(mark)
touch_ tap 667 1600
wait_state "$t" 'app=waydroid.org.fdroid.fdroid ' 90 >/dev/null || inconclusive "F-Droid did not come up: $(state_now)"
sleep 3

# Home, then back to it from Recent apps.
touch_ swipe 540 2390 540 1200 200
sleep 3
t=$(mark)
touch_ swipehold 540 2390 540 1600 300 700
wait_state "$t" 'panel=recents' 4 >/dev/null || inconclusive "Recent apps did not open: $(state_now)"
sleep 1
t=$(mark)
touch_ tap 540 1300
wait_state "$t" 'panel=none app=waydroid.org.fdroid.fdroid ' 6 >/dev/null || inconclusive "F-Droid did not come back: $(state_now)"
sleep 2
python3 "$tools/keys.py" power+voldown
for _ in $(seq 1 10); do
    sleep 1
    [ "$(android)" = active ] || fail "Android stopped with F-Droid on screen: $(state_now)"
done
case "$(state_now)" in
    *" windows=0 "*) fail "F-Droid's window went: $(state_now)" ;;
esac
pass "Android kept running and F-Droid kept its window"
