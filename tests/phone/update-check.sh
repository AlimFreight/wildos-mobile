#!/bin/sh
# wild-update check --json, as the phone's user, answers with one JSON
# object whatever happens: up-to-date or available from a server, or an
# error that says why (no server set, no connection, a bad signature).
. "$(dirname "$0")/lib.sh"
out=$(as_wild /usr/bin/wild-update check --json 2>/tmp/update-check.err)
echo "$out"
status=$(printf '%s' "$out" | python3 -c 'import json,sys; o=json.load(sys.stdin); print(o["status"] if o["status"]==o["state"] else "mismatch")' 2>/dev/null)
case "$status" in
    up-to-date|available) echo "PASS wild-update check --json: $status"; exit 0 ;;
    error)
        printf '%s' "$out" | python3 -c 'import json,sys; sys.exit(0 if json.load(sys.stdin)["error"] else 1)' \
            && { echo "PASS wild-update check --json: a clear error"; exit 0; }
        echo "FAIL error without a reason"; exit 1 ;;
    *) echo "FAIL not the JSON Settings reads"; cat /tmp/update-check.err; exit 1 ;;
esac
