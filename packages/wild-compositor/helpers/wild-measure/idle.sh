#!/bin/sh
# idle.sh NAME SECONDS: CPU, wakeups (context switches) and RSS of a process
name=$1; secs=${2:-30}
pid=$(pgrep -x "$name" | head -1)
[ -n "$pid" ] || { echo "no $name"; exit 1; }
hz=$(getconf CLK_TCK)
snap() {
  cs=0; for t in /proc/$pid/task/*; do
    v=$(awk '/voluntary_ctxt_switches/ {s+=$2} END {print s}' $t/status); cs=$((cs+v)); done
  set -- $(cut -d' ' -f14,15 /proc/$pid/stat); echo "$cs $(( $1 + $2 ))"
}
a=$(snap); sleep "$secs"; b=$(snap)
set -- $a $b
cs=$(( $3 - $1 )); ticks=$(( $4 - $2 ))
rss=$(awk '/VmRSS/ {print $2}' /proc/$pid/status)
pss=$(awk '/^Pss:/ {s+=$2} END {print s}' /proc/$pid/smaps_rollup)
threads=$(ls /proc/$pid/task | wc -l)
awk -v n="$name" -v p=$pid -v s=$secs -v cs=$cs -v t=$ticks -v hz=$hz -v r=$rss -v ps=$pss -v th=$threads 'BEGIN { printf "%s pid=%d secs=%d wakeups_per_s=%.2f cpu_pct=%.3f rss_kb=%d pss_kb=%d threads=%d\n", n, p, s, cs/s, t*100/hz/s, r, ps, th }'
