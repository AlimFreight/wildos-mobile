#!/bin/sh
# Fetches Flare's service layer at the pinned revision and applies our
# patches, so the engine builds from a known tree. The patches are small and
# meant for upstream (docs/decisions.md, Zignal).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
rev=93a6331dd6a488ae9c4f1af3f08a5402d110dee6
# Bump stamp when the patches or this script change, so trees refetch.
stamp="$rev-2"
dest="$here/third_party/flare-backend"
if [ -f "$dest/.zignal-rev" ] && [ "$(cat "$dest/.zignal-rev")" = "$stamp" ]; then
    exit 0
fi
rm -rf "$dest"
mkdir -p "$here/third_party"
git -c core.autocrlf=false clone -q https://gitlab.com/schmiddi-on-mobile/flare-backend.git "$dest"
git -c safe.directory="$dest" -C "$dest" -c advice.detachedHead=false checkout -q "$rev"
for p in "$here"/patches/*.patch; do
    git -c safe.directory="$dest" -C "$dest" apply "$p"
done
# The engine's own Cargo.lock pins every crate; flare-backend's workspace lock
# would only make a second, unused set of pins (and a second vendored copy
# in the source archive).
rm -f "$dest/Cargo.lock"
echo "$stamp" > "$dest/.zignal-rev"
