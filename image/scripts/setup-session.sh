#!/bin/sh
# Boots straight into the Wild OS session after the disk is unlocked: the
# disk PIN has just been entered, and the session starts on its own lock
# screen.
#
# When that session ends (a crash, a logout) greetd starts the same session
# again rather than Phrog: only the first shell of a start gets the unlock
# token (pin-sync), so the new one starts locked and asks for the PIN.
# Phrog's password login was the wrong screen for a phone, and on the
# OnePlus 6T, 2026-12-09, a session that died at once followed by Phrog
# sent the phone into Qualcomm's crash dump mode.
set -e

user="$(getent passwd | awk -F: '$3 >= 1000 && $3 < 65534 { print $1; exit }')"
[ -n "$user" ] || { echo "no user to log in" >&2; exit 1; }

# The session runs on VT 1, where the boot splash is: Plymouth quits with
# its last frame kept, and a switch to another VT then waited forever on
# the VT it left behind, so the session never started (seen on the Pixel 6).
# Staying on VT 1 needs no switch, as GNOME's login screen does it. The
# phone has no keyboard, so tty1 has no console login to give way to.
cat > /etc/greetd/wild.toml <<EOT
[terminal]
vt = 1

[initial_session]
command = "/usr/bin/wild-session"
user = "$user"

[default_session]
command = "/usr/bin/wild-session"
user = "$user"
EOT

# Our config file instead of greetd's own.
mkdir -p /etc/systemd/system/greetd.service.d
cat > /etc/systemd/system/greetd.service.d/wild.conf <<EOT
[Service]
ExecStart=
ExecStart=greetd --config /etc/greetd/wild.toml
EOT

systemctl mask getty@tty1.service
