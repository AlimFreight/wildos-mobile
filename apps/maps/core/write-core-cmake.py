#!/usr/bin/env python3
"""Writes wild-core.cmake for a built CoMaps checkout: the include
directories and definitions the engine's map library compiles with, and the
static libraries the desktop app links, in its order. Qt libraries are left
out; the app links the platform's Qt itself."""

import json
import os
import shlex
import subprocess
import sys

core = os.path.abspath(sys.argv[1])
build = os.path.join(core, "build")

with open(os.path.join(build, "compile_commands.json")) as f:
    commands = json.load(f)
entry = next(c for c in commands if "/libs/map/" in c["file"])
args = shlex.split(entry["command"]) if "command" in entry else entry["arguments"]
includes, defines, isystem = [], [], []
i = 0
while i < len(args):
    a = args[i]
    if a in ("-I", "-isystem"):
        (includes if a == "-I" else isystem).append(args[i + 1])
        i += 2
        continue
    if a.startswith("-I"):
        includes.append(a[2:])
    elif a.startswith("-isystem"):
        isystem.append(a[8:])
    elif a.startswith("-D"):
        defines.append(a[2:])
    i += 1


def absolute(p):
    return p if os.path.isabs(p) else os.path.normpath(os.path.join(entry["directory"], p))


includes = [absolute(p) for p in includes + isystem if "qt6" not in p.lower()]
defines = [d for d in defines if not d.startswith("QT_")]

link = subprocess.run(["ninja", "-C", build, "-t", "commands", "desktop"], capture_output=True, text=True,
                      check=True).stdout.strip().splitlines()[-1]
libs = []
link = next(part for part in link.split("&&") if " -o " in part)
# The desktop app's own parts (widgets, its GPS source, the map generator,
# command line flags) and desktop OpenGL are not for the phone; the app
# links OpenGL ES itself.
skip = ("qt_common", "location_service", "generator/", "gflags", "libGLX", "libOpenGL")
for tok in shlex.split(link):
    if any(s in tok for s in skip):
        continue
    if tok.endswith(".a"):
        path = absolute(os.path.join(build, tok)) if not os.path.isabs(tok) else tok
        if path not in libs:
            libs.append(path)
    elif tok.startswith("-l") and tok not in libs:
        libs.append(tok)
    elif tok.endswith(".so") and "Qt6" not in tok and tok not in libs:
        libs.append(tok)

def cmake_list(name, values):
    return "set({} \"{}\")\n".format(name, ";".join(v.replace('"', '\\"') for v in values))

sys.stdout.write("# Written by apps/maps/core/write-core-cmake.py; do not edit.\n")
sys.stdout.write(cmake_list("WILD_MAPS_CORE_INCLUDES", includes))
sys.stdout.write(cmake_list("WILD_MAPS_CORE_DEFINES", defines))
sys.stdout.write(cmake_list("WILD_MAPS_CORE_LIBS", libs))
sys.stdout.write("set(WILD_MAPS_CORE_DATA \"{}\")\n".format(os.path.join(core, "data")))

espeak = os.path.join(core, "wild", "espeak-install")
if os.path.isdir(espeak):
    archives = []
    for root, _, names in os.walk(os.path.join(core, "wild", "espeak-ng", "build")):
        archives += [os.path.join(root, n) for n in names if n.endswith(".a")]
    # libespeak-ng first, then what it uses.
    archives.sort(key=lambda p: (not os.path.basename(p).startswith("libespeak"), p))
    sys.stdout.write(cmake_list("WILD_MAPS_ESPEAK_LIBS", archives))
    sys.stdout.write("set(WILD_MAPS_ESPEAK_INCLUDE \"{}\")\n".format(os.path.join(espeak, "include")))
    sys.stdout.write("set(WILD_MAPS_ESPEAK_DATA \"{}\")\n".format(os.path.join(espeak, "share", "espeak-ng-data")))
