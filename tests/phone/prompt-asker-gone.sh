#!/bin/sh
# An app closed while its permission prompt is up must take the prompt with
# it. It did not (2026-11-27): the prompt stayed for an app that was gone,
# the home bar stayed hidden and the next app never came to the front.
# Raises Maps' location prompt, kills Maps, and fails if the prompt is
# still pending a few seconds later.
. "$(dirname "$0")/lib.sh"
set -u

store() {
    as_wild busctl --user call org.freedesktop.impl.portal.PermissionStore \
        /org/freedesktop/impl/portal/PermissionStore \
        org.freedesktop.impl.portal.PermissionStore "$@"
}

unlock || inconclusive "the phone did not unlock"
# With a grant stored there would be no prompt; put it back at the end.
had=$(store GetPermission sss location location org.wildos.Maps 2>/dev/null | grep -o '"[a-z-]*"' | head -1 | tr -d '"')
store DeletePermission sss location location org.wildos.Maps >/dev/null 2>&1

pkill -x wild-maps
sleep 1
t=$(mark)
launch org.wildos.Maps
wait_state "$t" 'app=org.wildos.Maps' 15 >/dev/null || inconclusive "Maps did not come up"
sleep 6
# Maps that was following the position asks as it starts; otherwise
# Show where I am asks.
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
pkill -x wild-maps
gone=$(wait_state "$t" 'prompt=false' 5)
if [ -n "$had" ]; then
    store SetPermission sbssas location true location org.wildos.Maps 1 "$had" >/dev/null 2>&1
fi
[ -n "$gone" ] || fail "the prompt stayed up after Maps ended: $(state_now)"
pass "the prompt went with the app"
