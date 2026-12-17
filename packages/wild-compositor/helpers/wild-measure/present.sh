#!/bin/sh
# present.sh DEMO_LOG: frame intervals the display actually showed, from the
# demo's presentation feedback, while a gesture or animation was running
# (press to sprang-back or home, open to opened).
awk '
$1=="event" && ($3=="press" || $3=="open") { on=1; last=0; next }
$1=="event" && ($3=="sprang-back" || $3=="home" || $3=="opened") { on=0; next }
$1=="discarded" { if (on) disc++; next }
$1=="present" && on { if (last) print $3-last; last=$3; n++ }
END { print "#discarded " disc+0 > "/dev/stderr" }
' "$1" | sort -n > /tmp/iv.txt
awk -v period=16.667 '
{ v[NR]=$1; s+=$1; if ($1 > period*1.5) late++; if ($1 > period*1.5) missed += int($1/period+0.5)-1 }
END {
  n=NR; if (!n) { print "no frames"; exit }
  printf "intervals=%d mean_ms=%.2f p50=%.2f p90=%.2f p99=%.2f max=%.2f over_25ms=%d missed_vsyncs=%d\n",
    n, s/n, v[int(n*0.5)+1], v[int(n*0.9)+1], v[(int(n*0.99)+1>n)?n:int(n*0.99)+1], v[n], late+0, missed+0
}' /tmp/iv.txt
