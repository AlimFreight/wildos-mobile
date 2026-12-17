#!/bin/sh
# Builds the CoMaps engine for the phone (arm64) from a checkout that
# build-core.sh has already built for the build machine:
#
#   apps/maps/core/build-core-arm64.sh HOST_CORE_DIR ARM64_CORE_DIR
#
# Run it in the arm64 app image (ci/store/cross-arm64.Dockerfile) with
# CMAKE_TOOLCHAIN_FILE set to ci/store/aarch64.cmake. The styles, symbols,
# strings and eSpeak's voice data do not depend on the processor, and
# making them runs tools the engine has just built, so they are copied from
# the host build; only the libraries are compiled again, for arm64. Point
# WILD_MAPS_CORE at ARM64_CORE_DIR when building the app for the phone.
set -eu

export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-8}"
here="$(cd "$(dirname "$0")" && pwd)"
host="${1:?usage: build-core-arm64.sh HOST_CORE_DIR ARM64_CORE_DIR}"
core="${2:?usage: build-core-arm64.sh HOST_CORE_DIR ARM64_CORE_DIR}"
toolchain="${CMAKE_TOOLCHAIN_FILE:?set CMAKE_TOOLCHAIN_FILE to ci/store/aarch64.cmake}"

[ -f "$host/wild-core.cmake" ] || { echo "$host is not a built core (no wild-core.cmake)" >&2; exit 1; }

# What the engine and the desktop app it is linked through need, for arm64
# (build-env/Containerfile has the same for the build machine).
deps="libegl-dev libfreetype-dev libgles-dev libharfbuzz-dev libicu-dev libssl-dev libx11-dev
      libxcursor-dev libxi-dev libxinerama-dev libxrandr-dev qt6-svg-dev zlib1g-dev"
missing=""
for d in $deps; do dpkg -s "$d:arm64" >/dev/null 2>&1 || missing="$missing $d:arm64"; done
if [ -n "$missing" ]; then
    apt-get update -qq
    # shellcheck disable=SC2086
    apt-get install -y -q --no-install-recommends $missing >/tmp/core-deps.log 2>&1 || { tail -20 /tmp/core-deps.log; exit 1; }
fi

mkdir -p "$core"
# Source and generated data; not the host's objects or eSpeak build.
tar -C "$host" --exclude=./build --exclude=./wild/espeak-ng/build --exclude=./wild/espeak-install \
    --exclude=./wild-core.cmake -cf - . | tar -C "$core" -xf -

cmake -S "$core" -B "$core/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DCMAKE_BUILD_TYPE=Release \
    -DSKIP_TESTS=ON \
    -DUSE_CCACHE=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
cmake --build "$core/build" --target desktop

# eSpeak NG: the library for arm64, the voice data from the host build
# (compiling it runs espeak-ng itself).
espeak="$core/wild/espeak-ng"
cmake -S "$espeak" -B "$espeak/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DBUILD_SHARED_LIBS=OFF \
    -DUSE_MBROLA=OFF -DUSE_LIBSONIC=OFF -DUSE_LIBPCAUDIO=OFF \
    -DUSE_ASYNC=OFF -DUSE_KLATT=OFF -DUSE_SPEECHPLAYER=OFF \
    -DESPEAK_BUILD_MANPAGES=OFF
cmake --build "$espeak/build" --target espeak-ng
mkdir -p "$core/wild/espeak-install"
cp -a "$host/wild/espeak-install/include" "$host/wild/espeak-install/share" "$core/wild/espeak-install/"

python3 "$here/write-core-cmake.py" "$core" > "$core/wild-core.cmake"
echo "built CoMaps for arm64 in $core"
