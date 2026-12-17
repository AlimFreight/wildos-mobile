#!/usr/bin/env bash
# Headless boot test. Runs inside the build container (tools/build.sh test-boot).
#   tools/test-boot.sh --image FILE --out DIR [--check tests/boot/x.sh ...]
# With no --check, every script in tests/boot/ runs.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"

args=("$@")
has_check=0
for a in "$@"; do [ "$a" = --check ] && has_check=1; done
if [ "$has_check" = 0 ]; then
    for c in "$here"/../tests/boot/*.sh; do args+=(--check "$c"); done
fi

exec python3 -u "$here/boot_check.py" "${args[@]}"
