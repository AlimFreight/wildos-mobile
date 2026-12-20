#!/bin/sh
# drawtimes.sh DEMO_LOG FRAME_LOG: wild-compositor draw times during the
# demo's gestures and animations, and outside them.
awk '
FNR==NR {
  if ($1=="event" && ($3=="press" || $3=="open")) start=$2*1000
  if ($1=="event" && ($3=="sprang-back" || $3=="home" || $3=="opened")) { s[++n]=start; e[n]=$2*1000 }
  next
}
$1=="frame" {
  inside=0
  for (i=1; i<=n; i++) if ($2>=s[i] && $2<=e[i]) { inside=1; break }
  print (inside ? "gesture" : "other"), $3, $4, $5, $6
}' "$1" "$2" > /tmp/dt.txt
for k in gesture other; do
  awk -v k=$k '$1==k { print $2 }' /tmp/dt.txt | sort -n > /tmp/dt-$k.txt
  awk -v k=$k '{ v[NR]=$1; s+=$1 } END { n=NR; if (!n) { print k ": no frames"; exit }
    i99=int(n*0.99)+1; if (i99>n) i99=n
    printf "%s: frames=%d draw_us mean=%.0f p50=%d p90=%d p99=%d max=%d\n", k, n, s/n, v[int(n*0.5)+1], v[int(n*0.9)+1], v[i99], v[n] }' /tmp/dt-$k.txt
  awk -v k=$k '$1==k { d+=$3; m++; if ($4) so++ } END { if (m) printf "%s: mean_damage_px=%.0f scanned_out=%d\n", k, d/m, so+0 }' /tmp/dt.txt
done
