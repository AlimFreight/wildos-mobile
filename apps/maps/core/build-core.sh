#!/bin/sh
# Builds the CoMaps engine that Wild Maps links in, once, into a checkout
# outside the app (it takes about 2.5 GB and 20 minutes on 24 cores, too
# much to redo for each of wild-app-repo's two reproducibility builds).
#
#   apps/maps/core/build-core.sh CORE_DIR
#
# Run it in the maps build container (apps/maps/build-env). CORE_DIR gets
# the CoMaps source at the pinned commit, Wild OS's patches, the generated
# styles and symbols, a release build of the engine's static libraries, and
# wild-core.cmake, which tells apps/maps/CMakeLists.txt what to include and
# link. Point WILD_MAPS_CORE at CORE_DIR when building the app.
set -eu

COMAPS_URL=https://codeberg.org/comaps/comaps.git
COMAPS_COMMIT=8e94727d9f6f423dceb0bff3c514d52b8cbc749a

# Four jobs by default, so a shared build machine stays usable.
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"

here="$(cd "$(dirname "$0")" && pwd)"
core="${1:?usage: build-core.sh CORE_DIR}"

if [ ! -d "$core/.git" ]; then
    git clone "$COMAPS_URL" "$core"
fi
cd "$core"
git config --global --add safe.directory '*'
if [ "$(git rev-parse HEAD)" != "$COMAPS_COMMIT" ]; then
    git fetch --depth 1 origin "$COMAPS_COMMIT"
    git checkout --force "$COMAPS_COMMIT"
fi
git submodule update --init --recursive --depth 1

# Wild OS changes to the engine, each explained in its file.
git checkout -- libs/platform/platform_linux.cpp
for p in "$here"/patches/*.patch; do
    git apply "$p"
done

# Styles, symbols, strings and search categories. The world maps are not
# fetched here; the app downloads them like any other region. configure.sh
# puts protobuf 3.x in a .venv of its own, because the style compiler does
# not take Debian's 4.x.
SKIP_MAP_DOWNLOAD=1 ./configure.sh

cmake -S . -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DSKIP_TESTS=ON \
    -DUSE_CCACHE=OFF \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
# The desktop app is built only for its link line: it pulls in every engine
# library the map needs, in an order the linker accepts.
cmake --build build --target desktop

# eSpeak NG for spoken directions: a static library with only the plain
# synthesizer (no MBROLA, no sound output of its own; the app plays the
# samples), and its data with the dictionaries for the languages CoMaps
# has turn instructions in.
ESPEAK_TAG=1.52.0
espeak="$core/wild/espeak-ng"
if [ ! -d "$espeak/.git" ]; then
    git clone --depth 1 --branch "$ESPEAK_TAG" https://github.com/espeak-ng/espeak-ng.git "$espeak"
fi
cmake -S "$espeak" -B "$espeak/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DBUILD_SHARED_LIBS=OFF \
    -DUSE_MBROLA=OFF -DUSE_LIBSONIC=OFF -DUSE_LIBPCAUDIO=OFF \
    -DUSE_ASYNC=OFF -DUSE_KLATT=OFF -DUSE_SPEECHPLAYER=OFF \
    -DESPEAK_BUILD_MANPAGES=OFF
cmake --build "$espeak/build"
cmake --install "$espeak/build" --prefix "$core/wild/espeak-install"

python3 "$here/write-core-cmake.py" "$core" > "$core/wild-core.cmake"
echo "built CoMaps $COMAPS_COMMIT in $core"
