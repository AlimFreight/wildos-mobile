#!/bin/sh
# Makes a deliberately broken release from a good one, for
# tests/emu/system-update.py: the same system with the shell replaced by a
# program that exits at once, so the new system starts but never becomes
# healthy and the bootloader has to return to the one before.
#   make-broken-release.sh GOOD_RELEASE_DIR VERSION OUT_DIR
# Runs in the build or emulator container (erofs-utils, mkbootimg, rauc).
set -eu

good=$1
version=$2
out=$3
repo=$(cd "$(dirname "$0")/../.." && pwd)
device=qemu-x86
name=wildos-mobile-$device

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/tree/usr" "$out"

# The good system, as a tree (the hash tree after the erofs image is
# ignored: the superblock gives the image's own size).
fsck.erofs --extract="$work/tree/usr" --preserve --force "$good/system.img" >/dev/null
printf '#!/bin/sh\necho "wild-shell: broken on purpose by make-broken-release.sh" >&2\nexit 1\n' \
    > "$work/tree/usr/libexec/wild-shell"
chmod 0755 "$work/tree/usr/libexec/wild-shell"
release=$(readlink -f "$work/tree/usr/lib/os-release" 2>/dev/null || true)
case "$release" in
    "$work"/tree/*) ;;
    *) release="$work/tree/usr/lib/$(readlink "$work/tree/usr/lib/os-release")" ;;
esac
sed -i "s/^IMAGE_VERSION=.*/IMAGE_VERSION=$version/" "$release"

"$repo/image/scripts/seal.sh" "$name" "$work/tree" "$out/$name.system.erofs"

# The good release's kernel and initramfs, and its command line without
# what tools/wild-release adds.
unpack_bootimg --boot_img "$good/boot.img" --out "$work/boot" >/dev/null
cp "$work/boot/kernel" "$out/$name.vmlinuz"
cp "$work/boot/ramdisk" "$out/$name.boot-initrd"
# Header version 0: the command line at 64 (512 bytes), its rest at 608.
dd if="$good/boot.img" bs=1 skip=64 count=512 2>/dev/null | tr -d '\000' > "$work/cmd"
dd if="$good/boot.img" bs=1 skip=608 count=1024 2>/dev/null | tr -d '\000' >> "$work/cmd"
tr ' ' '\n' < "$work/cmd" | grep -v -e '^root=' -e '^rw$' -e '^wildos\.' -e '^$' | tr '\n' ' ' \
    > "$out/$name.boot-cmdline"

python3 "$repo/tools/wild-release" image --device "$device" --artifacts "$out" \
    --version "$version" --no-disk
