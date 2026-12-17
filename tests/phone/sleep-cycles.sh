#!/bin/sh
# Not a pass/fail test: runs N suspend cycles the way the phone really
# sleeps (systemctl suspend, so the system-sleep hooks run, as wild-shell's
# logind call does) with an RTC alarm to wake each one, and logs each to
# /var/lib/wildos-sleeptest/log, synced, so a hang leaves its trail. While it
# runs, the hardware watchdog keeps counting through suspend (kernel patch
# 0117) for MARGIN seconds: a sleep that never wakes resets the phone.
# Run as root, detached (the USB console drops in every sleep):
#
#   systemd-run --unit=sleep-cycles sh sleep-cycles.sh 100 40 87
#
# A fourth argument tries deep suspend instead: gs101_deep.ko (from
# devices/google-oriole/power-tests, next to this script) is loaded at that
# stage and systemd is told to use deep through a file in /run, which a
# reboot clears, so a hang the watchdog resets comes back to s2idle.
# DEEP_HINT=6 asks the firmware for SLEEP_HSI1ON instead of SYS_SLEEP;
# DEEP_ARGS passes other gs101_deep parameters (e.g. mif_aon_off=1).
#
# PM_TEST=devices (or freezer, platform, processors, core) stops each cycle
# at that stage, waits 5 s and resumes, through /sys/power/pm_test: a hang
# that still happens there is in that stage or before it, not in the sleep
# itself. A reset clears it.
set -u
cycles=${1:-20}
sleep_s=${2:-60}
margin=${3:-180}
stage=${4:-}
dir=/var/lib/wildos-sleeptest
log=$dir/log
mkdir -p "$dir"
say() { echo "$(date +%T) $*" >> "$log"; sync; }

# About 1 RTC wake in 10 comes 30 to 36 s late (3 Dec: 96 s for a 60 s
# alarm), and the margin is capped at 87 s, so a margin under sleep + 45
# resets a phone that was only waking late. That was every "s2idle hang"
# of 2 Dec. The driver silently caps the margin at the watchdog's maximum.
eff=$margin
[ "$eff" -gt 87 ] && eff=87
if [ "$eff" -gt 0 ] && [ "$eff" -lt $((sleep_s + 45)) ]; then
    say "margin $eff s (asked $margin, cap 87) is too close to $sleep_s s of sleep (late RTC wakes): use sleep <= $((eff - 45)) s"
    exit 1
fi
param=/sys/module/s3c2410_wdt/parameters/suspend_margin
if [ -w "$param" ]; then
    echo "$margin" > "$param"
else
    say "no suspend_margin (kernel without patch 0117): a hang will not reset"
fi
# Named to sort after the image's 90-s2idle.conf: drop-ins apply in name order.
deep=/run/systemd/sleep.conf.d/99-deep-test.conf
trap 'echo 0 > "$param" 2>/dev/null; for s in /sys/devices/system/cpu/cpu*/cpuidle/state[1-9]; do echo 0 > "$s/disable"; done 2>/dev/null; echo none > /sys/power/pm_test 2>/dev/null; rm -f "$deep"; say "stopped"' EXIT
# dash skips the EXIT trap when a signal kills it (systemctl stop sends TERM),
# which left the watchdog margin and the cores' sleep states set.
trap 'exit 1' INT TERM HUP
# NO_CPU_SLEEP=1 leaves the cores only WFI (every deeper cpuidle state
# disabled), to tell a hang in the cores' power-down from one elsewhere in
# the sleep. A reset puts the states back.
if [ "${NO_CPU_SLEEP:-}" = 1 ]; then
    for s in /sys/devices/system/cpu/cpu*/cpuidle/state[1-9]; do
        echo 1 > "$s/disable"
    done
fi
# Entries into each cpuidle state through s2idle, summed over all cores: shows
# whether the sleep reached the cores' power-down at all.
s2idle_entries() {
    cat /sys/devices/system/cpu/cpu*/cpuidle/state1/s2idle/usage 2>/dev/null | awk '{n += $1} END {print n + 0}'
}
if [ -n "${PM_TEST:-}" ]; then
    echo "$PM_TEST" > /sys/power/pm_test || { say "pm_test $PM_TEST refused"; exit 1; }
fi
if [ -n "$stage" ]; then
    rmmod gs101_deep 2>/dev/null
    insmod "$(dirname "$0")/gs101_deep.ko" stage="$stage" ${DEEP_HINT:+hint=$DEEP_HINT} ${DEEP_ARGS:-} || { say "gs101_deep did not load"; exit 1; }
    mkdir -p "$(dirname "$deep")"
    printf '[Sleep]\nMemorySleepMode=deep\n' > "$deep"
    say "deep suspend, gs101_deep stage $stage: $(dmesg | grep gs101_deep | tail -3 | tr '\n' ' ')"
fi

say "start: $cycles cycles of $sleep_s s, watchdog margin $margin s, mem_sleep $(cat /sys/power/mem_sleep), pm_test $(cat /sys/power/pm_test)"
i=1
while [ "$i" -le "$cycles" ]; do
    ok=$(cat /sys/power/suspend_stats/success)
    bad=$(cat /sys/power/suspend_stats/fail)
    before=$(date +%s)
    idle0=$(s2idle_entries)
    rtcwake -m no -s "$sleep_s" >/dev/null 2>&1
    say "cycle $i: suspending"
    systemctl suspend -i
    # systemctl returns once the request is queued; the sleep and the wake
    # happen behind it.
    waited=0
    while [ "$(cat /sys/power/suspend_stats/success)" = "$ok" ] \
          && [ "$(cat /sys/power/suspend_stats/fail)" = "$bad" ] && [ "$waited" -lt $((sleep_s + 120)) ]; do
        sleep 1
        waited=$((waited + 1))
    done
    after=$(date +%s)
    irq=$(cat /sys/power/pm_wakeup_irq 2>/dev/null)
    name=$(awk -v q="$irq:" '$1==q {print $NF}' /proc/interrupts)
    if [ "$(cat /sys/power/suspend_stats/fail)" != "$bad" ]; then
        say "cycle $i: FAILED to suspend ($(cat /sys/power/suspend_stats/last_failed_dev 2>/dev/null))"
    else
        # Wi-Fi back: the time from wake until NetworkManager has it
        # connected again (the hook reloads bcmdhd).
        w=0
        while ! nmcli -t -f DEVICE,STATE dev 2>/dev/null | grep -q '^wlan0:connected$' && [ "$w" -lt 60 ]; do
            sleep 1
            w=$((w + 1))
        done
        mode=$(dmesg | grep "PM: suspend entry" | tail -1 | sed 's/.*(\(.*\))/\1/')
        say "cycle $i: back after $((after - before)) s ($mode), woken by irq $irq ($name), core sleeps $(( $(s2idle_entries) - idle0 )), Wi-Fi $( [ "$w" -lt 60 ] && echo "up in $w s" || echo "NOT back in 60 s")$( [ -n "$stage" ] && echo ", $(dmesg | grep 'gs101_deep: resumed' | tail -1 | sed 's/.*resumed/resumed/')")"
    fi
    sleep 15
    i=$((i + 1))
done
say "done: $cycles cycles"
