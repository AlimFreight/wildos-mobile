#!/bin/sh
# Not a test: unlocks with the screen held on, runs the touch.py steps given,
# then takes a screenshot the way a person does, so a screen can be looked
# at from the PC without the 30 s timeout turning it off in between.
#
#   sh shot-steps.sh tap 540 1200 wait 500 hold 151 1234 700
. "$(dirname "$0")/lib.sh"

unlock || { echo "the phone did not unlock"; exit 2; }
[ $# -gt 0 ] && touch_ "$@"
sleep 1
python3 "$tools/keys.py" power+voldown
sleep 2
ls -t /home/wild/Pictures/Screenshots | head -1
