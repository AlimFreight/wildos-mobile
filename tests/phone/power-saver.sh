#!/bin/sh
# Battery Saver changes something on this phone (wildos-power-profile):
# in power-saver every CPU cluster but the smallest is capped and dirty
# writeback slows; balanced puts both back. Also that wild-power-saver runs.
. "$(dirname "$0")/lib.sh"
before=$(powerprofilesctl get 2>/dev/null) || { echo "FAIL power-profiles-daemon is not answering"; exit 1; }
trap 'as_wild powerprofilesctl set "$before" >/dev/null 2>&1' EXIT
fail=0
check() { if eval "$2"; then echo "ok: $1"; else echo "not ok: $1"; fail=1; fi; }

check "wildos-power-profile.service runs" "systemctl is-active -q wildos-power-profile.service"
check "wild-power-saver.service runs" "as_wild systemctl --user is-active -q wild-power-saver.service"

capped() {
    for d in /sys/devices/system/cpu/cpufreq/policy*; do
        [ "$(cat "$d/scaling_max_freq")" -lt "$(cat "$d/cpuinfo_max_freq")" ] && echo "${d##*/}"
    done
}

# The session's user sets it, as the shell does: polkit must allow that.
check "the user can switch to power-saver" "as_wild powerprofilesctl set power-saver"
sleep 2
check "power-saver: a cluster is capped ($(capped | tr '\n' ' '))" "[ -n \"\$(capped)\" ]"
check "power-saver: writeback slowed" "[ \"\$(cat /proc/sys/vm/dirty_writeback_centisecs)\" -gt 500 ]"
/usr/lib/wildos-mobile/wildos-power-profile status

as_wild powerprofilesctl set balanced
sleep 2
check "balanced: no cluster capped" "[ -z \"\$(capped)\" ]"
check "balanced: writeback back to 500" "[ \"\$(cat /proc/sys/vm/dirty_writeback_centisecs)\" = 500 ]"

[ "$fail" = 0 ] && echo "PASS battery saver caps the CPU and lets go" && exit 0
echo "FAIL battery saver"
exit 1
