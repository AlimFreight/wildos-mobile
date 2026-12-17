#!/bin/sh
# M1: the image boots to the stock Phosh lock screen (Phrog greeter on Phoc).

check() {
    name="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS $name"; else echo "FAIL $name"; fi
}

check "greetd is running" systemctl is-active --quiet greetd
check "phoc compositor is running" pgrep -x phoc
# From M4 the Wild OS session starts instead; Phrog is the fallback greeter.
check "a greeter or shell is on screen" sh -c "pgrep -x phrog || pgrep -f /usr/libexec/wild-shell"
check "system reached a running state" sh -c 'systemctl is-system-running | grep -qE "running|degraded"'

failed="$(systemctl --failed --no-legend --plain | awk '{print $1}' | tr '\n' ' ')"
[ -n "$failed" ] && echo "note: failed units: $failed"
exit 0
