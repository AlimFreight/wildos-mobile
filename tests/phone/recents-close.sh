#!/bin/sh
# Closing an app from Recent apps with a swipe up: the cards left glide into
# the gap, and each card's live window must glide with it. It flickered
# (2026-11-27, "not every time"): a card's glide did not keep the frame
# loop that places the windows running, so windows were left behind their
# cards. The shell logs any window out of place once a close has settled.
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
# Fresh copies: an app left open by an earlier run only comes to the front.
pkill -x wild-contacts; pkill -x wild-settings; pkill -x wild-calculator
sleep 2
for app in org.wildos.Contacts org.wildos.Settings org.wildos.Calculator; do
    t=$(mark)
    launch "$app"
    wait_state "$t" "app=$app" 15 >/dev/null || inconclusive "$app did not come up"
    sleep 2
done

for round in 1 2; do
    t=$(mark)
    touch_ swipehold 540 2390 540 1600 300 700
    wait_state "$t" 'panel=recents' 4 >/dev/null || inconclusive "Recent apps did not open: $(state_now)"
    sleep 1
    t=$(mark)
    # The card in the middle, flung up.
    touch_ swipe 540 1300 540 150 150
    for _ in 1 2 3 4 5 6; do
        journalctl _COMM=wild-shell --since "@$t" -o cat --no-pager 2>/dev/null | grep -q 'cards settled after a close' && break
        sleep 1
    done
    log=$(journalctl _COMM=wild-shell --since "@$t" -o cat --no-pager 2>/dev/null)
    printf '%s\n' "$log" | grep -q 'cards settled after a close' || inconclusive "the close never settled (round $round)"
    bad=$(printf '%s\n' "$log" | grep 'card window out of place' | head -2)
    [ -z "$bad" ] || fail "round $round: $bad"
    # Out of Recent apps for the next round.
    touch_ tap 540 200
    sleep 1
done
pass "two closes from Recent apps, every card window stayed on its card"
