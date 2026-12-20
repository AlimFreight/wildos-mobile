#!/bin/sh
# Unattended sleep soak that survives its own hangs: runs sleep-cycles.sh in
# phases and is started again at every boot by wildos-sleep-overnight.service,
# so after a watchdog reset it counts the hang and carries on with the cycles
# the phase still owes. Disables the service when every phase is done.
# Summary: /var/lib/wildos-sleeptest/overnight.
#
#   install -m 644 wildos-sleep-overnight.service /etc/systemd/system/
#   systemctl enable --now wildos-sleep-overnight
#
# Phases: name, environment, cycles, seconds asleep.
set -u
here=$(cd "$(dirname "$0")" && pwd)
dir=/var/lib/wildos-sleeptest
sum=$dir/overnight
state=$dir/overnight.state
max_hangs=4
mkdir -p "$dir"
note() { echo "$(date '+%F %T') $*" >> "$sum"; sync; }

phases="s2idle:-:200:40"

[ -f "$state" ] || echo "0 0 0 0" > "$state"
# phase index, cycles done in it, hangs in it, run in progress (1 = a run was
# going when the phone last went down)
read -r ph done hangs running < "$state"

if [ "$running" = 1 ]; then
    n=$(grep -c 'back after' "$dir/log" 2>/dev/null); n=${n:-0}
    done=$((done + n))
    hangs=$((hangs + 1))
    note "phase $ph: RESET after $n good cycles in that run (hang $hangs, $done done); last lines:"
    tail -3 "$dir/log" >> "$sum"
    journalctl -b -1 -k --no-pager 2>/dev/null | tail -3 >> "$sum"
    mv "$dir/log" "$dir/log.hang-$ph-$hangs" 2>/dev/null
    echo "$ph $done $hangs 0" > "$state"
    sync
fi

i=0
for p in $phases; do
    if [ "$i" -lt "$ph" ]; then i=$((i + 1)); continue; fi
    name=${p%%:*}; rest=${p#*:}
    envv=${rest%%:*}; rest=${rest#*:}
    cycles=${rest%%:*}; secs=${rest#*:}
    while [ "$done" -lt "$cycles" ] && [ "$hangs" -lt "$max_hangs" ]; do
        left=$((cycles - done))
        note "phase $i $name: run of $left cycles"
        echo "$i $done $hangs 1" > "$state"
        rm -f "$dir/log"
        sync
        if [ "$envv" = - ]; then
            sh "$here/sleep-cycles.sh" "$left" "$secs" 87
        else
            env "$envv" sh "$here/sleep-cycles.sh" "$left" "$secs" 87
        fi
        n=$(grep -c 'back after' "$dir/log" 2>/dev/null); n=${n:-0}
        done=$((done + n))
        cp "$dir/log" "$dir/log.$name-$done" 2>/dev/null
        echo "$i $done $hangs 0" > "$state"
        sync
        [ "$n" -eq 0 ] && break
    done
    note "PHASE $name: $done cycles, $hangs hangs"
    i=$((i + 1))
    ph=$i; done=0; hangs=0
    echo "$ph 0 0 0" > "$state"
    sync
done
note "ALL DONE"
systemctl disable wildos-sleep-overnight 2>/dev/null
