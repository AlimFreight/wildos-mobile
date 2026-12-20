#!/bin/sh
# The second tap in a text field shows Chromium's cursor handle, and Qt's
# default handle crashed the Browser (SIGSEGV in createTouchHandleDelegate,
# found on DuckDuckGo's search box, 2026-11-27). Opens a DuckDuckGo results
# page, whose search box sits under the address bar, and taps it twice,
# three times over. Fails on a new Browser core or a Browser that is gone,
# and is inconclusive (exit 2) when the keyboard never saw a text field,
# because then the taps proved nothing.
. "$(dirname "$0")/lib.sh"
set -u
cores() { coredumpctl list --no-pager -q 2>/dev/null | grep -c wild-browser; }
running() { pgrep -f /app/files/bin/wild-browser >/dev/null; }
# The keyboard's input context logs each time a focused text field sends
# it the text around the cursor.
focused() {
    journalctl _UID=1000 --since "@$start" --no-pager -o cat 2>/dev/null |
        grep -c 'wild.inputcontext: sent surrounding'
}

# The search box of a results page, in panel pixels (1080 x 2400).
box_x=360 box_y=486

before=$(cores)
unlock || inconclusive "the phone did not unlock"
pkill -f /app/files/bin/wild-browser
sleep 1
start=$(date +%s)
launch org.wildos.Browser 'https://duckduckgo.com/?q=wild+os'
i=0
until running || [ $i -ge 20 ]; do sleep 1; i=$((i + 1)); done
running || { echo "FAIL Browser did not start"; exit 1; }
# Let the page load before touching it.
sleep 8
for i in 1 2 3; do
    touch_ tap $box_x $box_y wait 900 tap $box_x $box_y wait 1500
done
sleep 2

after=$(cores)
if [ "$after" -gt "$before" ]; then
    echo "FAIL Browser crashed ($((after - before)) new core)"
    coredumpctl info --no-pager -1 2>/dev/null | grep -A4 'Stack trace' | head -5
    exit 1
fi
running || { echo "FAIL Browser is gone without a core"; exit 1; }
n=$(focused)
[ "$n" -gt 0 ] || { echo "INCONCLUSIVE no text field took focus"; exit 2; }
echo "PASS Browser survived repeated taps in a text field ($n focus updates)"
