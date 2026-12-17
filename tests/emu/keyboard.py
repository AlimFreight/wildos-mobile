#!/usr/bin/env python3
"""The on-screen keyboard: it comes up when a text field is tapped (and
only then), types into a Wild app with taps on its keys, capitalises the
start of a sentence, puts a full stop on two spaces, corrects a typo on
space and gives the word back on backspace, fills in a tapped suggestion,
switches to the numbers page, repeats a held backspace, types a swiped
word, moves the cursor along the space bar, deletes words picked by a
swipe left from backspace, goes away when
pulled down and comes back when the field is tapped, and goes away when
the field does. Then, in a window of test fields (wild-keyboard --fields):
a number pad for digits, PINs and amounts, a dial pad for phone numbers,
"@" and ".com" for addresses, and nothing suggested or learned in a
password field.

Uses Messages in demo mode (the prototype's conversations, nothing sent).
The keyboard's state comes from its trace (wild.keyboard.state), which
development images switch on with the text typed (/etc/wild-session.env).
"""

import re
import sys
import time

from emulib import H, W, check, emu, expect, finish, lock, shot, state, unlock

SCALE = W / 390
APP = "org.wildos.Messages"

# Key geometry in design points, as in packages/wild-keyboard/qml/Layouts.js.
KEYS_TOP = 8 + 41 + 10
ROWS = ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
ROW_LEFT = [7.5, 26.5, 64.5]
PITCH = 38
KEY_W = 33
# Bottom row (board v4): 123 56, emoji 44, space 148, full stop 40, return 76.
SPACE_X = 3 + 56 + 5 + 44 + 5 + 74


def kb_state():
    out = emu("sh", "journalctl -b --no-pager -o cat _COMM=wild-keyboard "
                    "| grep 'wild.keyboard.state' | tail -n 1", check=False)
    line = out.splitlines()[-1] if out else ""
    line = line.split("wild.keyboard.state", 1)[-1]
    text = ""
    if ' text="' in line:
        line, text = line.split(' text="', 1)
        text = text[:-1] if text.endswith('"') else text
    s = dict(re.findall(r"(\w+)=(\S*)", line))
    s["text"] = text.replace("\\n", "\n")
    return s


def trace_lines():
    return emu("sh", "journalctl -b --no-pager -o cat _COMM=wild-keyboard | grep 'wild.keyboard.state'",
               check=False).splitlines()


def wait_kb(timeout=5, **want):
    end = time.monotonic() + timeout
    s = {}
    while time.monotonic() < end:
        s = kb_state()
        if all(s.get(k) == v for k, v in want.items()):
            return True, s
        time.sleep(0.3)
    return False, s


def expect_kb(what, timeout=5, **want):
    ok, s = wait_kb(timeout, **want)
    check(what, ok, f"wanted {want}, keyboard says {s}")
    return ok, s


class Keyboard:
    def __init__(self, height_px):
        self.height = height_px
        self.top = H - height_px

    def point(self, x, y):
        return round(x * SCALE), round(self.top + y * SCALE)

    def letter(self, ch):
        for r, row in enumerate(ROWS):
            i = row.find(ch.lower())
            if i >= 0:
                return self.point(ROW_LEFT[r] + i * PITCH + KEY_W / 2, KEYS_TOP + r * 54 + 22)
        raise ValueError(ch)

    def tap(self, x, y):
        emu("tap", x, y)
        time.sleep(0.12)

    def type(self, text):
        for ch in text:
            if ch == " ":
                self.space()
            else:
                self.tap(*self.letter(ch))

    def shift(self):
        self.tap(*self.point(4.5 + 22, KEYS_TOP + 2 * 54 + 22))

    def backspace(self):
        self.tap(*self.point(385.5 - 22, KEYS_TOP + 2 * 54 + 22))

    def numbers(self):
        self.tap(*self.point(3 + 28, KEYS_TOP + 3 * 54 + 22))

    def space(self):
        self.tap(*self.point(SPACE_X, KEYS_TOP + 3 * 54 + 22))

    def suggestion(self, slot):
        """Taps a suggestion: 0 left, 1 middle (the best), 2 right."""
        self.tap(*self.point(48 + 334 / 6 + slot * 334 / 3, 8 + 20))

    def tool(self, name):
        """Taps the tools row: cog, clip, left, right, or the pill."""
        x = {"cog": 28, "clip": 72, "left": 116, "right": 160, "pill": 310}[name]
        self.tap(*self.point(x, 8 + 20))


def gestures(kb):
    """Swipe typing, the space bar as a trackpad, and swiping left from
    backspace to delete words, starting from an empty field."""
    bx, by = kb.point(385.5 - 22, KEYS_TOP + 2 * 54 + 22)
    emu("swipe", bx, by, bx, by, "--ms", 5000)
    ok, s = expect_kb("a long hold on backspace empties the field", text="")

    for word, want in (("hello", "Hello"), ("world", "Hello world")):
        points = []
        for ch in word:
            x, y = kb.letter(ch)
            if points[-2:] != [x, y]:
                points += [x, y]
        emu("path", *points, "--ms", 160 * len(word))
        expect_kb(f"swiping {word} types it", text=want)
    ok, s = wait_kb(3)
    check("the swipe's other readings wait in the bar",
          len([w for w in s.get("suggestions", "").split("|") if w]) >= 2, str(s))

    # Left from backspace: one word picked, then let go.
    mark = len(trace_lines())
    emu("swipe", bx, by, bx - (16 + 12) * SCALE, by, "--ms", 600)
    expect_kb("swiping left from backspace deletes the last word", text="Hello ")
    check("the word was highlighted while the finger was down",
          any("selected=5" in line for line in trace_lines()[mark:]), "no selection in the trace")
    # Out and back to the key: nothing goes.
    emu("path", bx, by, bx - (16 + 40) * SCALE, by, bx, by, "--ms", 900)
    time.sleep(0.5)
    expect_kb("swiping back to backspace deletes nothing", text="Hello ")

    # Along the space bar: three characters left, then back.
    sx, sy = kb.point(SPACE_X, KEYS_TOP + 3 * 54 + 22)
    step = (14 + 3 * 10 + 5) * SCALE
    emu("swipe", sx, sy, sx - step, sy, "--ms", 600)
    expect_kb("swiping along space moves the cursor back", text="Hel")
    emu("swipe", sx, sy, sx + step, sy, "--ms", 600)
    expect_kb("and forward again", text="Hello ")
    shot("keyboard-gestures")

    # The tools row, brought back by the cog while suggestions are on.
    kb.tool("cog")
    expect_kb("with suggestions on, the cog brings the tools back", bar="tools")
    kb.tool("left")
    expect_kb("the left arrow moves the cursor back", text="Hello")
    kb.tool("right")
    expect_kb("and the right arrow forward", text="Hello ")

    # Copy the field's text with the app's own shortcut: the clipboard
    # panel offers it, and a tap types it.
    emu("key", "ctrl+a")
    emu("key", "ctrl+c")
    emu("key", "end")
    expect_kb("a copy reaches the keyboard's clipboard", clips="1")
    kb.tool("clip")
    expect_kb("the clipboard button opens recent copies", panel="clipboard")
    shot("keyboard-clipboard")
    kb.tap(W / 2, H - kb.height + (44 + 26) * SCALE)
    expect_kb("tapping a copy types it", text="Hello Hello ", panel="none")


# wild-keyboard --fields (FieldsTest.qml): one field per kind, 52 points
# high and 8 apart from 40 points down.
FIELDS = ["digits", "pin", "password", "email", "url", "phone", "number", "text"]


def field_point(name):
    return W / 2 + 60, (40 + 26 + 60 * FIELDS.index(name)) * SCALE


def pad_key(kb, row, col):
    """A key on the number or dial pad: three 124 point keys a row."""
    return kb.point(4 + col * 129 + 62, KEYS_TOP + row * 54 + 22)


def fields(command="wild-keyboard --fields"):
    """What a field is for picks the keys, and secrets stay secret. command
    can run the window elsewhere, such as inside an app's sandbox:
    wild-apps run ID -- /usr/bin/wild-keyboard --fields."""
    emu("user", "pkill -f 'wild-keyboard --field[s]'; true", check=False)
    time.sleep(1)
    emu("user", "env $(systemctl --user show-environment | grep -E '^(QT|XDG|LANG|WAYLAND|DBUS)' | xargs) "
                f"setsid {command} >/dev/null 2>&1 &")
    if not expect("the test fields open", timeout=15, app="org.wildos.KeyboardFields", home=False):
        return

    emu("tap", *field_point("digits"))
    ok, s = expect_kb("a digits field gets the number pad", page="numpad", purpose="2", visible="true")
    kb = Keyboard(int(s.get("height", round(300 * SCALE))))
    shot("keyboard-numpad")
    check("and no suggestions", s.get("bar") == "tools", str(s))
    kb.tap(*pad_key(kb, 1, 0))
    kb.tap(*pad_key(kb, 0, 1))
    expect_kb("its keys type digits", text="42")
    # A label is empty space: nothing takes the tap.
    emu("tap", 60, (40 + 26 + 60 * FIELDS.index("text")) * SCALE)
    expect_kb("tapping empty space puts the keyboard away", visible="false")
    emu("tap", *field_point("digits"))
    expect_kb("and tapping the field brings it back", visible="true", page="numpad")

    emu("tap", *field_point("pin"))
    ok, s = expect_kb("a PIN field gets the number pad too", page="numpad", purpose="9")
    check("with no clipboard or suggestions", s.get("bar") == "tools" and s.get("suggestions", "") == "", str(s))

    emu("tap", *field_point("password"))
    ok, s = expect_kb("a password field gets letters", page="letters", purpose="8")
    check("and no suggestion row", s.get("bar") == "tools" and s.get("suggestions", "") == "", str(s))
    kb.type("zebrafish ")
    time.sleep(6)  # past the learned words' save
    learned = emu("user", "cat ~/.local/share/wildos/keyboard/learned.tsv 2>/dev/null; true", check=False)
    check("nothing typed in a password field is learned", "zebrafish" not in learned.lower(), learned[-200:])

    emu("tap", *field_point("email"))
    ok, s = expect_kb("an email field gets letters", page="letters", purpose="6")
    shot("keyboard-email")
    kb.tap(*kb.point(3 + 56 + 5 + 22, KEYS_TOP + 3 * 54 + 22))
    expect_kb("with an @ key beside space", text="@")

    emu("tap", *field_point("url"))
    ok, s = expect_kb("a web address gets letters", page="letters", purpose="5")
    kb.tap(*kb.point(SPACE_X, KEYS_TOP + 3 * 54 + 22))
    expect_kb("with .com where space would be", text=".com")

    emu("tap", *field_point("phone"))
    expect_kb("a phone field gets the dial pad", page="dialpad", purpose="4")
    shot("keyboard-dialpad")
    kb.tap(*pad_key(kb, 3, 0))
    expect_kb("whose bottom left key types +", text="+")

    emu("tap", *field_point("number"))
    expect_kb("an amount gets the number pad", page="numpad", purpose="3")
    kb.tap(*pad_key(kb, 3, 0))
    expect_kb("with a decimal point", text=".")

    emu("user", "pkill -f 'wild-keyboard --field[s]'; true", check=False)
    expect_kb("closing the window puts the keyboard away", visible="false")


def open_conversation(launch=True):
    if launch:
        emu("user", "pkill -f 'wild-messages --demo'; true", check=False)
        time.sleep(1)
        # With the session's environment, as the shell starts apps (it
        # holds QT_IM_MODULES, which picks Wild OS's input context).
        emu("user", "env $(systemctl --user show-environment | grep -E '^(QT|XDG|LANG)' | xargs) "
                    "setsid wild-messages --demo >/dev/null 2>&1 &")
    ok, _ = __import__("emulib").wait_state(15, app=APP, home=False)
    if not ok:
        # An older shell leaves a window started elsewhere behind home:
        # open Messages from All apps, which brings the running one forward.
        emu("swipe", W / 2, H * 0.7, W / 2, H * 0.25, "--ms", 300)
        time.sleep(1)
        emu("tap", W / 2, H - (29 + 30) * SCALE)
        time.sleep(0.5)
        emu("type", "Messages")
        time.sleep(1)
        emu("tap", (8 + 374 / 8) * SCALE, (58 + 40 + 22 + 18 + 4 + 6 + 30) * SCALE)
    expect("Messages opens", timeout=12, app=APP, home=False, panel="none")
    # Sam's conversation, the first in the list (Conversation board).
    emu("tap", W / 2, 270)
    time.sleep(1.5)


def main():
    lock()
    if not unlock():
        expect("unlocks with the PIN", locked=False)
        return finish("keyboard")
    expect("starts unlocked", locked=False)

    # Start from what the keyboard knows out of the box; this is also
    # Settings' way of clearing what it has learned.
    emu("user", "gdbus call --session --dest org.wildos.Keyboard --object-path /org/wildos/Keyboard "
                "--method org.wildos.Keyboard.ClearLearned")
    left = emu("user", "test -e ~/.local/share/wildos/keyboard/learned.tsv && echo kept || echo gone",
               check=False)
    check("clearing forgets the learned words", left.endswith("gone"), left)

    # Out of the box: suggestions off (keyboard.conf without the key).
    emu("user", "rm -f ~/.config/wildos/keyboard.conf")
    open_conversation()
    s = kb_state()
    check("no keyboard before a field is tapped", s.get("visible") != "true", str(s))

    # The composer sits at the bottom of the conversation.
    emu("tap", W / 2, H - 24 * SCALE - 32 * SCALE)
    ok, s = expect_kb("tapping the composer brings the keyboard up", visible="true")
    if not ok:
        return finish("keyboard")
    shot("keyboard-up")
    height = int(s.get("height", round(300 * SCALE)))
    kb = Keyboard(height)
    expect_kb("suggestions start off: the tools row shows", bar="tools")
    time.sleep(1)  # the keys' surface takes touches once it has drawn
    kb.tool("cog")
    expect_kb("the cog opens the keyboard settings", panel="settings")
    shot("keyboard-settings")
    kb.tap(W - 40, H - height + 22 * SCALE)
    expect_kb("Done closes them", panel="none")
    kb.tool("pill")
    expect_kb("the pill turns suggestions on", bar="suggestions")
    expect_kb("a new message starts with a capital", shift="auto")

    kb.type("im ")
    expect_kb("a lone \"im\" becomes \"I'm\"", text="I'm ")
    kb.type("nearlu")
    expect_kb("letters go into the field", text="I'm nearlu")
    expect_kb("a typo offers its fix as the bold suggestion", autocorrect="nearly")
    kb.space()
    expect_kb("space puts the fix in", text="I'm nearly ")
    kb.backspace()
    expect_kb("backspace gives the typed word back", text="I'm nearlu")
    kb.space()
    expect_kb("and the kept word is not corrected again", text="I'm nearlu ")
    kb.space()
    expect_kb("two spaces make a full stop", text="I'm nearlu. ")
    expect_kb("and the next letter is a capital", shift="auto")

    kb.type("see yo")
    ok, s = expect_kb("suggestions follow the word being typed", text="I'm nearlu. See yo")
    kb.suggestion(1)
    ok, s = wait_kb(5)
    check("a tapped suggestion replaces the word and adds a space",
          s.get("text", "").startswith("I'm nearlu. See ") and s.get("text", "").endswith(" "), str(s))
    shot("keyboard-typed")

    kb.shift()
    expect_kb("shift capitalises the next letter", shift="once")
    kb.shift()
    expect_kb("tapping it again turns it off", shift="off")
    kb.numbers()
    expect_kb("123 shows numbers and symbols", page="numbers")
    shot("keyboard-numbers")
    kb.numbers()
    expect_kb("ABC goes back to letters", page="letters")
    kb.tap(*kb.point(3 + 56 + 5 + 22, KEYS_TOP + 3 * 54 + 22))
    expect_kb("the smiley key opens the emoji", page="emoji")
    shot("keyboard-emoji")
    kb.tap(*kb.point(4 + 28, KEYS_TOP + 3 * 54 + 22))
    expect_kb("and ABC comes back from them", page="letters")

    before = kb_state().get("text", "")
    x, y = kb.point(385.5 - 22, KEYS_TOP + 2 * 54 + 22)
    emu("swipe", x, y, x, y, "--ms", 1500)
    time.sleep(0.5)
    after = kb_state().get("text", "")
    check("holding backspace keeps deleting", len(after) <= len(before) - 5, f"{before!r} -> {after!r}")

    gestures(kb)

    # Pulling the suggestion bar down puts the keyboard away; tapping the
    # field brings it back.
    emu("swipe", W / 2, kb.point(0, 8 + 19)[1], W / 2, kb.point(0, 8 + 19)[1] + 80, "--ms", 250)
    expect_kb("pulling the suggestions down puts the keyboard away", visible="false")
    emu("tap", W / 2, H - 24 * SCALE - 32 * SCALE)
    expect_kb("tapping the field brings it back", visible="true")

    # The conversation is a list: a tap on it that no message takes puts
    # the keyboard away, and the composer brings it back.
    emu("tap", W / 2, 200)
    expect_kb("tapping the conversation puts the keyboard away", visible="false")
    emu("tap", W / 2, H - 24 * SCALE - 32 * SCALE)
    expect_kb("and the composer brings it back", visible="true")

    # Back to the list: the field goes, and the keyboard with it.
    emu("tap", 43, 76)
    expect_kb("leaving the field puts the keyboard away", visible="false")

    emu("user", "pkill -f 'wild-messages --demo'; true", check=False)
    fields()
    print(f"final state: {state()} {kb_state()}")
    return finish("keyboard")


if __name__ == "__main__":
    sys.exit(main())
