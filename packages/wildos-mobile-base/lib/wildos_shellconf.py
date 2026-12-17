"""Reading the shell's settings (~/.config/wildos/shell.conf, QSettings INI)
and waking up when they change, for the small services that act on them.

The file is the shell's and Settings'; these services only read it. QSettings
replaces it with a rename on every save, so the directory is watched, not
the file. inotify comes from libc through ctypes: the image has no
inotify module for Python, and a poll would wake the phone for nothing.
"""

import ctypes
import ctypes.util
import os
import select
import struct
import time

IN_MODIFY = 0x002
IN_ATTRIB = 0x004
IN_CLOSE_WRITE = 0x008
IN_MOVED_FROM = 0x040
IN_MOVED_TO = 0x080
IN_CREATE = 0x100
IN_DELETE = 0x200
IN_DELETE_SELF = 0x400
IN_MOVE_SELF = 0x800
IN_IGNORED = 0x8000
IN_ONLYDIR = 0x01000000
IN_CLOEXEC = 0o2000000
IN_NONBLOCK = 0o4000

_libc = ctypes.CDLL(ctypes.util.find_library("c") or "libc.so.6", use_errno=True)
_libc.inotify_init1.argtypes = [ctypes.c_int]
_libc.inotify_add_watch.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_uint32]
_libc.inotify_rm_watch.argtypes = [ctypes.c_int, ctypes.c_int]


def read_ini(path):
    """{"section/key": "value"} for a QSettings INI file; keys outside a
    section are QSettings' [General]. A file that is missing or half
    written reads as empty, which every caller treats as the defaults."""
    out = {}
    section = ""
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for raw in f:
                line = raw.strip()
                if not line or line[0] in "#;":
                    continue
                if line.startswith("[") and line.endswith("]"):
                    section = line[1:-1]
                    if section == "General":
                        section = ""
                    continue
                if "=" not in line:
                    continue
                k, v = line.split("=", 1)
                k, v = k.strip(), v.strip()
                if len(v) >= 2 and v[0] == v[-1] == '"':
                    v = v[1:-1]
                out[section + "/" + k if section else k] = v
    except OSError:
        pass
    return out


def as_bool(value, default):
    if value is None:
        return default
    return value.lower() in ("true", "1", "yes", "on")


def as_int(value, default):
    try:
        return int(value)
    except (TypeError, ValueError):
        return default


def shell_conf(home):
    return os.path.join(home, ".config", "wildos", "shell.conf")


class Watch:
    """Wakes when a file changes, appears or goes away, including when a
    directory on its way does not exist yet (a phone before its first
    login has no ~/.config/wildos)."""

    def __init__(self):
        self.fd = _libc.inotify_init1(IN_CLOEXEC | IN_NONBLOCK)
        if self.fd < 0:
            raise OSError(ctypes.get_errno(), "inotify_init1")
        self.targets = []
        self.wds = {}

    def add(self, path):
        self.targets.append(os.path.abspath(path))
        self._arm()

    def clear(self):
        for wd in list(self.wds):
            _libc.inotify_rm_watch(self.fd, wd)
        self.wds.clear()
        self.targets = []

    def _arm(self):
        for wd in list(self.wds):
            _libc.inotify_rm_watch(self.fd, wd)
        self.wds.clear()
        for target in self.targets:
            # Watch the deepest directory that exists on the way to the file.
            d = os.path.dirname(target)
            while not os.path.isdir(d) and d != "/":
                d = os.path.dirname(d)
            mask = (IN_CLOSE_WRITE | IN_MOVED_TO | IN_MOVED_FROM | IN_CREATE | IN_DELETE
                    | IN_ATTRIB | IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR)
            wd = _libc.inotify_add_watch(self.fd, d.encode(), mask)
            if wd >= 0:
                self.wds[wd] = d

    def wait(self, timeout=None):
        """Blocks until something relevant changed (True) or the timeout
        passes (False). Events for other files in the watched directories,
        and the kernel's answers to watches we removed ourselves, keep it
        waiting: returning on those made callers that re-arm on every pass
        spin a whole core."""
        deadline = None if timeout is None else time.monotonic() + timeout
        while True:
            left = None if deadline is None else max(0.0, deadline - time.monotonic())
            r, _, _ = select.select([self.fd], [], [], left)
            if not r:
                return False
            try:
                data = os.read(self.fd, 65536)
            except BlockingIOError:
                continue
            rearm = False
            relevant = False
            pos = 0
            while pos + 16 <= len(data):
                wd, mask, _, length = struct.unpack_from("iIII", data, pos)
                name = data[pos + 16:pos + 16 + length].rstrip(b"\0").decode(errors="replace")
                pos += 16 + length
                d = self.wds.get(wd)
                # IN_IGNORED for a wd we removed in clear() or _arm().
                if d is None:
                    continue
                if mask & (IN_IGNORED | IN_DELETE_SELF | IN_MOVE_SELF):
                    rearm = relevant = True
                    continue
                for target in self.targets:
                    full = os.path.join(d, name)
                    if full == target:
                        relevant = True
                    elif target.startswith(full + "/") and mask & (IN_CREATE | IN_MOVED_TO):
                        rearm = relevant = True
            if rearm:
                self._arm()
            if relevant:
                return True
