#!/bin/sh
# Maps asked for location at every start, although it had "Allow while
# using the app": wild-apps deleted that grant whenever the app ended
# (fixed in 0.5.4). Clears the grant, taps Show where I am, answers "Allow
# while using the app", then starts Maps again (it now follows the
# position, so it asks for location at start) and fails if the shell
# prompts again. Leaves the grant in place, as the person gave it.
. "$(dirname "$0")/lib.sh"
set -u

store() {
    as_wild busctl --user call org.freedesktop.impl.portal.PermissionStore \
        /org/freedesktop/impl/portal/PermissionStore \
        org.freedesktop.impl.portal.PermissionStore "$@"
}
start_maps() {
    pkill -x wild-maps
    sleep 1
    t=$(mark)
    launch org.wildos.Maps
    wait_state "$t" 'app=org.wildos.Maps' 15 >/dev/null || inconclusive "Maps did not come up"
    sleep 6
}

unlock || inconclusive "the phone did not unlock"
store DeletePermission sss location location org.wildos.Maps >/dev/null 2>&1

start_maps
# Maps that was following the position asks as it starts; otherwise Show
# where I am, at the bottom right of the map, asks.
if ! states_since "$t" | grep -q 'prompt=true'; then
    # Once more if the first tap came while Maps was still settling.
    asked=""
    for _ in 1 2; do
        t=$(mark)
        touch_ tap 966 1812
        asked=$(wait_state "$t" 'prompt=true' 6)
        [ -n "$asked" ] && break
    done
    [ -n "$asked" ] || inconclusive "Show where I am raised no prompt"
fi
t=$(mark)
touch_ tap 540 2019
wait_state "$t" 'prompt=false' 4 >/dev/null || fail "the prompt did not close on Allow while using the app"
sleep 2
store GetPermission sss location location org.wildos.Maps | grep -q '"' ||
    fail "no grant stored after Allow while using the app"

start_maps
t0=$(mark)
start_maps
asked=$(states_since "$t0" | grep -c 'prompt=true')
[ "$asked" -eq 0 ] || fail "Maps asked for location again after a restart ($asked prompt(s))"
store GetPermission sss location location org.wildos.Maps | grep -q '"' ||
    fail "the grant was gone after Maps closed"
pass "Allow while using the app lasted across two restarts of Maps"
