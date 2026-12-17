#!/bin/sh
# M4: wild-shell runs as the session's shell on Phoc, in place of Phosh.

check() {
    name="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS $name"; else echo "FAIL $name"; fi
}

user="$(getent passwd | awk -F: '$3 >= 1000 && $3 < 65534 { print $1; exit }')"
uid="$(id -u "$user")"

as_user() {
    runuser -u "$user" -- env XDG_RUNTIME_DIR="/run/user/$uid" \
        DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$uid/bus" "$@"
}

# The phone's own session (the boot test's serial login is a second one).
graphical_session() {
    for s in $(loginctl list-sessions --no-legend | awk '{print $1}'); do
        if [ "$(loginctl show-session "$s" -p Type --value)" = wayland ]; then
            echo "$s"
            return 0
        fi
    done
    return 1
}

owned_by_shell() { as_user busctl --user status "$1" 2>/dev/null | grep -q "Comm=wild-shell"; }
session_locked() { loginctl show-session "$(graphical_session)" -p LockedHint --value | grep -qx yes; }
session_is_wild() { pgrep -u "$user" -f "gnome-session.*--session=wild"; }

check "logged straight into a graphical session" graphical_session
check "the session is Wild OS" session_is_wild
check "phoc compositor is running" pgrep -x phoc
check "wild-shell is running" pgrep -f /usr/libexec/wild-shell
check "Phosh's own shell is not running" sh -c "! pgrep -x phosh"
check "wild-shell owns notifications" owned_by_shell org.freedesktop.Notifications
check "wild-shell owns the screensaver API" owned_by_shell org.gnome.ScreenSaver
check "the session starts locked" session_locked
check "new USB devices blocked while locked" sh -c '[ "$(usbguard get-parameter ImplicitPolicyTarget)" = block ]'
check "a notification is delivered to the shell" as_user gdbus call --session \
    --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
    --method org.freedesktop.Notifications.Notify \
    "Messages" 0 "" "Sam" "Running ten minutes late, save me a seat" "[]" "{}" 5000

# wild-shell's own log, for the test record.
journalctl -b --no-pager -o cat _COMM=wild-shell 2>/dev/null | grep -iE 'qml|warning|error|TypeError|ReferenceError' | head -40 | sed 's/^/note: /'
exit 0
