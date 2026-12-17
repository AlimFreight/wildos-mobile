#!/usr/bin/env bash
# The whole CI pipeline as one script, so it runs the same on a hosted runner
# and on a laptop. Hosted CI files only call into this.
#
#   ci/pipeline.sh            lint and packages (fast, every push)
#   ci/pipeline.sh --image    also build the QEMU image and boot-test it
#   ci/pipeline.sh --release  build an emulator release, test it, publish it
#                             (ci/stages/release.sh, docs/releasing.md)
#   ci/pipeline.sh --store    build, sign and publish the app store to staging
#                             and stable (ci/stages/store.sh, docs/store-hosting.md)
set -euo pipefail
cd "$(dirname "$0")/.."

with_image=0
with_release=0
with_store=0
case "${1:-}" in
    --image) with_image=1 ;;
    --release) with_release=1 ;;
    --store) with_store=1 ;;
    "") ;;
    *) echo "usage: ci/pipeline.sh [--image|--release|--store]" >&2; exit 2 ;;
esac

stage() {
    echo
    echo "=== stage: $1"
    shift
    "$@"
}

stage lint tools/build.sh lint
stage packages ci/stages/packages.sh
if [ "$with_image" = 1 ]; then
    stage image ci/stages/image.sh
fi
if [ "$with_release" = 1 ]; then
    stage release ci/stages/release.sh
fi
if [ "$with_store" = 1 ]; then
    stage store ci/stages/store.sh --promote
fi

echo
echo "=== pipeline passed"
