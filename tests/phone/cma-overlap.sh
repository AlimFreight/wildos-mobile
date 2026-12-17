#!/bin/sh
# Fails when a reusable (CMA) reserved-memory pool overlaps a no-map one.
# A reusable pool lends its pages to ordinary allocations; any that fall in
# a no-map region have no kernel mapping and oops on first copy. Reads the
# live device tree, so it sees the carve-outs U-Boot copies from ABL too.
# Bug: Tellygram freeze, 2026-11-26 (kernel patch 0014).
set -eu
rm_dir=/sys/firmware/devicetree/base/reserved-memory
[ -d "$rm_dir" ] || { echo "SKIP no reserved-memory node"; exit 0; }

regions=$(
    for n in "$rm_dir"/*/; do
        n=${n%/}
        [ -f "$n/reg" ] || continue
        if [ -e "$n/reusable" ]; then kind=reusable
        elif [ -e "$n/no-map" ]; then kind=nomap
        else continue; fi
        # #address-cells and #size-cells are 2 on gs101: hi lo hi lo.
        set -- $(od -An -tx4 --endian=big "$n/reg")
        [ $# -ge 4 ] || continue
        printf '%s %d %d %s\n' "$kind" $((0x$1$2)) $((0x$1$2 + 0x$3$4)) "${n##*/}"
    done
)

fail=0
echo "$regions" | while read -r k s e name; do
    [ "$k" = reusable ] || continue
    echo "$regions" | while read -r k2 s2 e2 name2; do
        [ "$k2" = nomap ] || continue
        if [ "$s" -lt "$e2" ] && [ "$s2" -lt "$e" ]; then
            printf 'FAIL %s [%#x-%#x) overlaps no-map %s [%#x-%#x)\n' "$name" "$s" "$e" "$name2" "$s2" "$e2"
        fi
    done
done > /tmp/cma-overlap.$$
if grep -q '^FAIL' /tmp/cma-overlap.$$; then
    grep '^FAIL' /tmp/cma-overlap.$$
    fail=1
fi
rm -f /tmp/cma-overlap.$$
[ "$fail" = 0 ] && echo "PASS no reusable pool overlaps a no-map region"
exit "$fail"
