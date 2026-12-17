#!/bin/sh
# Not part of the run (the phone sleeps through it and the serial line goes
# with it): lets the phone suspend on the charger once, wakes it with the
# power key after $1 seconds (default 30) and writes what the shell said to
# /tmp/sleep-wake.log. Run detached: setsid sh sleep-wake.sh 30 &
here=$(dirname "$0")
conf=/home/wild/.config/wildos/shell.conf
log=/tmp/sleep-wake.log
cp "$conf" /tmp/shell.conf.before
sed -i 's/^\[power\]$/[power]\nsuspendOnCharger=true/' "$conf"
start=$(date +%s)
python3 "$here/keys.py" power
sleep "${1:-30}"
python3 "$here/keys.py" power
sleep 3
cp /tmp/shell.conf.before "$conf"
chown wild:wild "$conf"
{
    journalctl _COMM=wild-shell --since "@$start" -o cat --no-pager 2>/dev/null |
        grep -E 'shell.power: (suspend|resumed|screen|could not|tap)'
    journalctl -k --since "@$start" -o cat --no-pager | grep -E 'PM: suspend (entry|exit)|device in suspend'
    echo "pm_wakeup_irq: $(cat /sys/power/pm_wakeup_irq 2>&1)"
} > "$log" 2>&1
