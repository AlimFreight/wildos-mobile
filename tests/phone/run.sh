#!/bin/sh
# The phone run: every test here, then the checks that cover the whole run.
# A build is not handed over while this fails (docs/fix-process.md).
#
#   sh run.sh [TEST...]       as root on the phone; all tests when none named
#
# Each test exits 0 (pass), 1 (fail) or 2 (inconclusive: it could not show
# either way, which also blocks). After them the run fails on any crash
# dump, kernel oops, BUG or warning, or QML error from the shell since it
# began, whichever test caused it.
here=$(cd "$(dirname "$0")" && pwd)
export TOOLS=$here
cd "$here" || exit 1

if [ $# -gt 0 ]; then
    tests=$*
else
    tests=$(ls *.sh | grep -vE '^(run|lib|wake|shot-steps|sleep-wake)\.sh$')
fi

start=$(date +%s)
cores_before=$(coredumpctl list --no-pager -q 2>/dev/null | wc -l)
failed=0 passed=0 unsure=0
for t in $tests; do
    t=${t%.sh}.sh
    began=$(date +%s)
    out=$(timeout 300 sh "$here/$t" 2>&1)
    rc=$?
    last=$(printf '%s\n' "$out" | grep -E '^(PASS|FAIL|INCONCLUSIVE|SKIP)' | tail -1)
    [ -n "$last" ] || last=$(printf '%s\n' "$out" | tail -1)
    took=$(( $(date +%s) - began ))
    case $rc in
        0) passed=$((passed + 1)); printf 'ok      %-28s %3ss  %s\n' "$t" "$took" "$last" ;;
        2) unsure=$((unsure + 1)); printf 'UNSURE  %-28s %3ss  %s\n' "$t" "$took" "$last" ;;
        *) failed=$((failed + 1)); printf 'FAIL    %-28s %3ss  %s\n' "$t" "$took" "$last"
           printf '%s\n' "$out" | tail -8 | sed 's/^/        | /' ;;
    esac
done

# Whole-run checks.
new_cores=$(( $(coredumpctl list --no-pager -q 2>/dev/null | wc -l) - cores_before ))
if [ "$new_cores" -gt 0 ]; then
    failed=$((failed + 1))
    echo "FAIL    crash dumps during the run: $new_cores"
    coredumpctl list --no-pager -q 2>/dev/null | tail -n "$new_cores" | sed 's/^/        | /'
fi
kern=$(journalctl -k --since "@$start" -o cat --no-pager 2>/dev/null |
    grep -E 'Internal error: Oops|kernel BUG at|WARNING: CPU|Unable to handle kernel|soft lockup|hung_task' )
if [ -n "$kern" ]; then
    failed=$((failed + 1))
    echo "FAIL    kernel trouble during the run:"
    printf '%s\n' "$kern" | head -5 | sed 's/^/        | /'
fi
qml=$(journalctl _COMM=wild-shell --since "@$start" -o cat --no-pager 2>/dev/null |
    grep -E 'TypeError|ReferenceError|is not a type|Cannot assign|non-existent|binding loop' | sort -u)
if [ -n "$qml" ]; then
    failed=$((failed + 1))
    echo "FAIL    shell QML errors during the run:"
    printf '%s\n' "$qml" | head -5 | sed 's/^/        | /'
fi

# A test that left the screen held on (keep_awake) would keep it lit for
# good after the run.
held=0
for p in $(pgrep -x python3); do
    if grep -q wildos-phone-tests "/proc/$p/cmdline" 2>/dev/null; then
        held=$((held + 1))
        kill "$p"
    fi
done
if [ "$held" -gt 0 ]; then
    failed=$((failed + 1))
    echo "FAIL    $held screen-on hold(s) left behind by the tests (ended now)"
fi

echo "---"
echo "passed $passed, failed $failed, inconclusive $unsure, $(( $(date +%s) - start )) s"
[ "$failed" -eq 0 ] && [ "$unsure" -eq 0 ]
