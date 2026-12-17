#!/bin/sh
# An Android app (Waydroid) taken home and opened again comes back drawn.
# Reported 2026-11-27: "minimising produces a black screen". F-Droid stands in
# for any Android app; the test is inconclusive without Waydroid.
. "$(dirname "$0")/lib.sh"
set -u

app=waydroid.org.fdroid.fdroid
command -v waydroid >/dev/null || inconclusive "Waydroid is not installed"
[ -f "/home/wild/.local/share/applications/$app.desktop" ] || inconclusive "F-Droid is not installed in Android"
unlock || inconclusive "the phone did not unlock"
# From home, so the launch below shows as a change of app.
case "$(state_now)" in
    *home=false*)
        t=$(mark)
        touch_ swipe 540 2390 540 1000 250
        wait_state "$t" 'home=true' 5 >/dev/null || inconclusive "could not get home first: $(state_now)"
        sleep 2 ;;
esac

# From cold: a window left from before would only be brought forward,
# which the shell does from its icon, not from the launch command.
waydroid shell -- am force-stop org.fdroid.fdroid 2>/dev/null
# Every way out of the test stops Android again.
trap 'as_wild systemctl --user stop wildos-android.service 2>/dev/null; release_awake' EXIT
sleep 2
t=$(mark)
launch "$app" || inconclusive "F-Droid could not be started"
wait_state "$t" "app=$app" 100 >/dev/null || inconclusive "F-Droid did not come up: $(state_now)"
sleep 5
first=$(screen_drawn)
[ "$first" -ge 5 ] || fail "F-Droid opened to a black screen ($first% drawn)"

t=$(mark)
touch_ swipe 540 2390 540 1000 250
wait_state "$t" 'home=true' 5 >/dev/null || fail "the swipe did not go home: $(state_now)"
sleep 3

# Back the way a person comes back: Recent apps, the card in the middle.
t=$(mark)
touch_ swipehold 540 2390 540 1600 300 700
wait_state "$t" 'panel=recents' 4 >/dev/null || inconclusive "Recent apps did not open: $(state_now)"
sleep 1
t=$(mark)
t0=$(date +%s%N)
touch_ tap 540 1300
wait_state "$t" "home=false panel=none app=$app" 30 >/dev/null || {
    states_since "$t" | sed 's/ homeApps.*//' | tail -8
    fail "F-Droid did not come back from Recent apps: $(state_now | sed 's/ homeApps.*//')"
}
took=$(( ($(date +%s%N) - t0) / 1000000 ))
[ "$took" -le 3000 ] || fail "F-Droid took $took ms to come back from Recent apps"
sleep 1
again=$(screen_drawn)
[ "$again" -ge 5 ] || fail "F-Droid came back black ($again% drawn, $first% before going home)"
# Android stopped again, so the tests after this one turn the screen and
# open apps with no Android running, as on a phone without it.
as_wild systemctl --user stop wildos-android.service 2>/dev/null
pass "F-Droid went home and came back drawn in $took ms ($first% then $again% drawn)"
