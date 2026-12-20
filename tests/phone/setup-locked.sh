#!/bin/sh
# First-run setup cannot be left before it is finished: over setup a swipe
# up from the bottom edge does not go home, a pull from the top does not
# open the pull-down, and Back on its first step does not close it. Read
# from the shell's own state lines. Setup is closed again at the end; the
# phone's own setup state (welcome-done) is not touched.
. "$(dirname "$0")/lib.sh"
set -u

unlock || inconclusive "the phone did not unlock"
t=$(mark)
as_wild systemd-run --user -q --collect -E WAYLAND_DISPLAY=wayland-0 wild-settings --welcome >/dev/null 2>&1
wait_state "$t" 'home=false .*app=org.wildos.Settings.Welcome' 20 >/dev/null || inconclusive "setup did not come up: $(state_now)"
sleep 1

finish() {
    pkill -f 'wild-settings --welcome' 2>/dev/null
    sleep 1
}

t=$(mark)
touch_ swipe 540 2330 540 1200 300
sleep 1.5
states_since "$t" | grep -q 'home=true' && { finish; fail "a swipe up over setup went home"; }

t=$(mark)
touch_ swipe 540 5 540 1400 300
sleep 1.5
states_since "$t" | grep -q -e 'panel=shade' -e 'panel=controls' && { finish; fail "the pull-down opened over setup"; }

t=$(mark)
touch_ swipe 2 1200 500 1200 250
sleep 2
pgrep -f 'wild-settings --welcome' >/dev/null || fail "Back on setup's first step closed it"
case "$(state_now)" in
    *app=org.wildos.Settings.Welcome*) ;;
    *) finish; fail "setup is no longer in front after Back: $(state_now)" ;;
esac

finish
pass "setup: no home, no pull-down, Back on the first step stays"
