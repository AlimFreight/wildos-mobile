#!/usr/bin/env bash
# Builds Wild OS platform apps for the phone (arm64) on an x86 machine, in
# the cross image (ci/store/cross-arm64.Dockerfile, built here if missing),
# into a stage that tools/wild-app-repo publish signs like any other.
#
#   ci/store/build-arm64.sh STAGE APPDIR...
#
# An app's build-depends file names Debian packages; libraries are taken
# for arm64 (NAME:arm64), tools (a name without -dev) for this machine.
set -euo pipefail
cd "$(dirname "$0")/../.."
stage=$1
shift
engine="${WILDOS_ENGINE:-docker}"
image="${WILDOS_CROSS_IMAGE:-wildos-apps-arm64}"

if ! "$engine" image inspect "$image" >/dev/null 2>&1; then
    "$engine" build -t "$image" -f ci/store/cross-arm64.Dockerfile ci/store
fi

extra=""
for a in "$@"; do
    [ -f "$a/build-depends" ] || continue
    for pkg in $(sed 's/#.*//' "$a/build-depends"); do
        case "$pkg" in
            *-dev) extra+=" $pkg:arm64" ;;
            *) extra+=" $pkg" ;;
        esac
    done
done

# Rust parts (cargo --target aarch64-unknown-linux-gnu, from the apps'
# CMake when cross-compiling) get the cross linker, the C compilers for
# crates with C in them, and pkg-config reading the arm64 libraries.
# Credentials some apps are built with (Chat's Telegram api_id and hash),
# from a KEY=value file kept outside the repo: WILDOS_APP_ENV=path.
envfile=()
[ -n "${WILDOS_APP_ENV:-}" ] && envfile=(--env-file "$WILDOS_APP_ENV")
# Maps links a CoMaps engine built once for arm64 (apps/maps/core/
# build-core-arm64.sh), mounted where it was built, since its
# wild-core.cmake names that path: WILD_MAPS_CORE_MOUNT=HOST_DIR:BUILT_AT.
if [ -n "${WILD_MAPS_CORE_MOUNT:-}" ]; then
    envfile+=(-v "$WILD_MAPS_CORE_MOUNT" -e "WILD_MAPS_CORE=${WILD_MAPS_CORE_MOUNT#*:}")
fi

MSYS_NO_PATHCONV=1 "$engine" run --rm "${envfile[@]}" -e "EXTRA_DEPS=$extra" -e CMAKE_TOOLCHAIN_FILE=/src/ci/store/aarch64.cmake \
    -e CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc \
    -e CC_aarch64_unknown_linux_gnu=aarch64-linux-gnu-gcc -e CXX_aarch64_unknown_linux_gnu=aarch64-linux-gnu-g++ \
    -e AR_aarch64_unknown_linux_gnu=aarch64-linux-gnu-ar \
    -e PKG_CONFIG_ALLOW_CROSS=1 -e PKG_CONFIG_aarch64_unknown_linux_gnu=aarch64-linux-gnu-pkg-config \
    -v "$PWD:/src" -w /src "$image" bash -c '
    set -e
    if [ -n "${EXTRA_DEPS// /}" ]; then
        apt-get update -qq
        # shellcheck disable=SC2086
        apt-get install -y -q --no-install-recommends $EXTRA_DEPS >/tmp/deps.log 2>&1 || { tail -20 /tmp/deps.log; exit 1; }
    fi
    python3 tools/wild-app-repo build --arch arm64 --out "$0" --badges apps/badges.json "$@"' "$stage" "$@"
