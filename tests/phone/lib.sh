# Shared by the phone tests. Sourced, never run. The tests run as root on
# the phone from the directory phone-run.ps1 unpacks them into, next to
# touch.py, keys.py and wake.sh from devices/google-oriole/bringup.

tools=${TOOLS:-$(cd "$(dirname "$0")" && pwd)}

as_wild() {
    runuser -u wild -- env XDG_RUNTIME_DIR=/run/user/1000 \
        DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus "$@"
}

touch_() { python3 "$tools/touch.py" "$@"; }

# The output's transform, through the same protocol the shell uses.
randr() {
    runuser -u wild -- env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0 wlr-randr "$@"
}

# Holds the screen on until the test ends. Without it a test that began
# with the screen already on (no key or touch to restart the idle clock)
# had the screen time out part way, and turns and taps then went to a dark
# screen. Uses the inhibit any app would (org.freedesktop.ScreenSaver).
keep_awake() {
    [ -n "${awake_pid:-}" ] && return 0
    rm -f /tmp/phone-test-awake.pid
    # runuser does not pass a kill on to its child, and leaked holders kept
    # the screen on for good; the holder writes its own pid to be killed by,
    # and also ends itself when the test's shell is gone.
    as_wild python3 -c '
import ctypes, dbus, os, signal, sys, time
ctypes.CDLL("libc.so.6").prctl(1, signal.SIGTERM)
open("/tmp/phone-test-awake.pid", "w").write(str(os.getpid()))
bus = dbus.SessionBus()
ss = dbus.Interface(bus.get_object("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver"),
                    "org.freedesktop.ScreenSaver")
ss.Inhibit("wildos-phone-tests", "a phone test is running")
signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
test = int(sys.argv[1])
while os.path.exists("/proc/%d" % test):
    time.sleep(1)
' "$$" >/dev/null 2>&1 &
    awake_pid=$!
    trap release_awake EXIT
}

release_awake() {
    [ -s /tmp/phone-test-awake.pid ] && kill "$(cat /tmp/phone-test-awake.pid)" 2>/dev/null
    rm -f /tmp/phone-test-awake.pid
    [ -n "${awake_pid:-}" ] && kill "$awake_pid" 2>/dev/null
    awake_pid=
}

# Screen on, upright, unlocked. A screen left turned (a test that turned it
# while it went off) draws the lock screen sideways and the unlock swipe
# goes nowhere, so it is put upright first. Fails when the phone is still
# locked after, which a test must not mistake for its own result.
unlock() {
    keep_awake
    sh "$tools/wake.sh"
    # Only when turned: even a change to the same transform reaches Android
    # (Waydroid) as a new display.
    if command -v wlr-randr >/dev/null && ! randr 2>/dev/null | grep -q 'Transform: normal'; then
        randr --output DSI-1 --transform normal 2>/dev/null
    fi
    sh "$tools/wake.sh" unlock
    sleep 0.5
    # A test that ended in Recent apps left it up, and the next test's app
    # then opened behind it: empty space at its top goes home.
    case "$(state_now)" in
        *panel=recents*) touch_ tap 540 200; sleep 1 ;;
    esac
    case "$(state_now)" in
        *locked=false*) return 0 ;;
        *) return 1 ;;
    esac
}

# Starts an app the way its icon does.
# A store app through wild-apps, a built-in one (Contacts, Settings) by
# its .desktop file's command.
launch() {
    if [ -d "/home/wild/.local/share/wildos/apps/$1" ]; then
        as_wild systemd-run --user -q --collect wild-apps run "$@" >/dev/null 2>&1
        return
    fi
    # Android apps' launchers are Waydroid's, in the user's own folder.
    desktop=/usr/share/applications/$1.desktop
    [ -f "$desktop" ] || desktop=/home/wild/.local/share/applications/$1.desktop
    cmd=$(sed -n 's/^Exec=//p' "$desktop" 2>/dev/null | head -1 | sed 's/ %[a-zA-Z]//g')
    [ -n "$cmd" ] || return 1
    # Android apps the way the shell opens them: Android started first.
    case "$cmd" in
        waydroid\ *) [ -x /usr/libexec/wildos-android/launch ] && cmd="/usr/libexec/wildos-android/launch ${cmd#waydroid }" ;;
    esac
    # shellcheck disable=SC2086 # the command and its arguments
    as_wild systemd-run --user -q --collect -E WAYLAND_DISPLAY=wayland-0 $cmd >/dev/null 2>&1
}

# How much of the screen between the status bar and the home bar is not
# black, in percent of sampled pixels, from a screenshot taken the way a
# person does (power and volume down). There is no image library on the
# phone, so the PNG is decoded here: rows unfiltered as PNG says, then
# every 8th pixel of every 8th row in the middle read for brightness. A
# black screen gives about 0; a dark app's background, text and icons
# still give far more than the 5 percent tests ask for.
screen_drawn() {
    dir=/home/wild/Pictures/Screenshots
    before=$(ls -t "$dir" 2>/dev/null | head -1)
    python3 "$tools/keys.py" power+voldown >/dev/null 2>&1
    f=
    for _ in $(seq 1 20); do
        sleep 0.25
        f=$(ls -t "$dir" 2>/dev/null | head -1)
        [ -n "$f" ] && [ "$f" != "$before" ] && break
    done
    [ -n "$f" ] && [ "$f" != "$before" ] || { echo -1; return; }
    python3 - "$dir/$f" <<'PY'
import struct, sys, zlib
d = open(sys.argv[1], "rb").read()
pos, idat, w, h, bpp = 8, b"", 0, 0, 4
while pos < len(d):
    n, kind = struct.unpack(">I4s", d[pos:pos + 8])
    body = d[pos + 8:pos + 8 + n]
    if kind == b"IHDR":
        w, h = struct.unpack(">II", body[:8])
        bpp = {6: 4, 2: 3}.get(body[9], 4)
    elif kind == b"IDAT":
        idat += body
    pos += 12 + n
raw = zlib.decompress(idat)
stride = w * bpp
prev = bytearray(stride)
top, bottom = h * 12 // 100, h * 88 // 100
lit = seen = 0
for y in range(bottom):
    ft = raw[y * (stride + 1)]
    row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
    if ft == 1:
        for i in range(bpp, stride):
            row[i] = (row[i] + row[i - bpp]) & 255
    elif ft == 2:
        row = bytearray((a + b) & 255 for a, b in zip(row, prev))
    elif ft == 3:
        for i in range(stride):
            left = row[i - bpp] if i >= bpp else 0
            row[i] = (row[i] + ((left + prev[i]) >> 1)) & 255
    elif ft == 4:
        for i in range(stride):
            a = row[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
    if y >= top and y % 8 == 0:
        for x in range(0, w, 8):
            r, g, b = row[x * bpp:x * bpp + 3]
            seen += 1
            lit += (r + g + b) > 3 * 10
    prev = row
print(lit * 100 // max(1, seen))
PY
    rm -f "$dir/$f"
}

# Seconds since the epoch, for reading the journal from a point on.
mark() { date +%s; }

# The shell's state lines (wild.shell.state) since a mark, newest last.
states_since() {
    journalctl _COMM=wild-shell --since "@$1" -o cat --no-pager 2>/dev/null |
        grep -E '^wild.shell.state: |^locked=' | sed 's/^wild.shell.state: //'
}

# Waits up to $3 seconds (default 5) for a state line since mark $1 that
# matches the extended regex $2. Prints the line found.
wait_state() {
    since=$1 want=$2 limit=${3:-5} n=0
    while [ "$n" -lt $((limit * 4)) ]; do
        line=$(states_since "$since" | grep -E "$want" | tail -1)
        [ -n "$line" ] && { echo "$line"; return 0; }
        sleep 0.25
        n=$((n + 1))
    done
    return 1
}

# The shell's latest state line, whatever it says.
state_now() {
    journalctl _COMM=wild-shell -n 400 -o cat --no-pager 2>/dev/null |
        grep -E 'locked=' | tail -1 | sed 's/^wild.shell.state: //'
}

pass() { echo "PASS $*"; exit 0; }
fail() { echo "FAIL $*"; exit 1; }
inconclusive() { echo "INCONCLUSIVE $*"; exit 2; }
