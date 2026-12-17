#!/usr/bin/env bash
# Builds the Pixel 6 (Tensor gs101) kernel as a Debian package: M8's
# gs101-mainline tree (mainline plus ports of Google's GPL drivers) built the
# way pixel6-mainline-nura's linux-postmarketos-gs101 builds it, which is
# what that project runs on oriole: its patches, its config and the extra
# options and out-of-tree drivers (Wi-Fi, SysMMU, modem, GNSS, AoC audio)
# its APKBUILD lists. Those are read from the APKBUILD itself, so a new pin
# brings them along. Wild OS's own options (wildos.config) go on last.
# Runs inside the build container:
#
#   docker run --rm -v REPO:/src -w /src wildos-mobile-build:dev kernel/gs101/build.sh
#
# Output in build/kernel/gs101/: the linux-image .deb, Image.lz4 (what the
# stock bootloader takes), the oriole device tree and kernelrelease.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
. "$here/kernel.conf"
out=$repo/build/kernel/gs101
cache=${WILDOS_CACHE:-$repo/build/cache}/kernel-gs101
# A Windows checkout mounted into the container is slow and has no modes.
work=/tmp/gs101-work
jobs=${WILDOS_KERNEL_JOBS:-$(nproc)}
mkdir -p "$out" "$cache"

# The container carries Debian packaging tools; this build also needs
# clang/LLVM (the tree is built with LLVM=1 upstream) and lz4.
need="flex bison bc libssl-dev libelf-dev rsync kmod cpio python3 dwarves clang lld llvm lz4"
missing=$(for p in $need; do dpkg -s "$p" >/dev/null 2>&1 || echo "$p"; done)
if [ -n "$missing" ]; then
    apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends $missing >/dev/null
fi

fetch() {
    [ -s "$cache/$2" ] && return 0
    curl -fsSL -o "$cache/$2.part" "$1" && mv "$cache/$2.part" "$cache/$2"
}
fetch "https://github.com/m8l8th814n-eng/gs101-mainline/archive/$KERNEL_COMMIT.tar.gz" "gs101-mainline-$KERNEL_COMMIT.tar.gz"
fetch "https://github.com/TheNoswad/pixel6-mainline-nura/archive/$PATCHES_COMMIT.tar.gz" "nura-$PATCHES_COMMIT.tar.gz"

rm -rf "$work" && mkdir -p "$work"
tar -C "$work" -xzf "$cache/gs101-mainline-$KERNEL_COMMIT.tar.gz"
tar -C "$work" -xzf "$cache/nura-$PATCHES_COMMIT.tar.gz"
src=$work/gs101-mainline-$KERNEL_COMMIT
pkg=$work/pixel6-mainline-nura-$PATCHES_COMMIT/device/testing/linux-postmarketos-gs101

# The APKBUILD's variables, without running any of its functions.
eval "$(sed -n '/^_extra_config=/,/^"$/p; /^_iommu_config=/,/^"$/p; /^_audio_config=/,/^"$/p;
                /^_gps_config=/,/^"$/p; /^_modem_config=/,/^"$/p; /^_audio_dirs=/p' "$pkg/APKBUILD")"

cd "$src"
for p in "$pkg"/0*.patch; do
    patch -p1 -s -N < "$p" || { echo "patch failed: ${p##*/}" >&2; exit 1; }
done
# Wild OS's own changes go on top of nura's, in name order.
for p in "$here"/patches-wildos/*.patch; do
    [ -e "$p" ] || continue
    patch -p1 -s -N < "$p" || { echo "patch failed: patches-wildos/${p##*/}" >&2; exit 1; }
done

K="make ARCH=arm64 LLVM=1 -j$jobs"
cp "$pkg/config-postmarketos-gs101.aarch64" .config
echo "$_extra_config" >> .config
cat "$here/wildos.config" >> .config
[ "${WILD_BRINGUP:-0}" = 1 ] && cat "$here/bringup.config" >> .config
$K olddefconfig >/dev/null
# olddefconfig drops a symbol whose dependencies are missing without a
# word; check every one we and the APKBUILD asked for.
bad=0
while IFS= read -r line; do
    line=${line#"${line%%[![:space:]]*}"}
    case $line in
        CONFIG_*=n) grep -qx "# ${line%=n} is not set" .config || { echo "dropped: $line" >&2; bad=1; } ;;
        CONFIG_*=*) grep -qx "$line" .config || { echo "dropped: $line" >&2; bad=1; } ;;
    esac
done < <(echo "$_extra_config"; cat "$here/wildos.config"; [ "${WILD_BRINGUP:-0}" = 1 ] && cat "$here/bringup.config")
[ "$bad" = 0 ] || echo "warning: options above did not take" >&2

export KBUILD_BUILD_USER=wildos KBUILD_BUILD_HOST=wildos KBUILD_BUILD_VERSION=1
log=$out/build.log
{
    $K Image.lz4 dtbs modules
    $K -C "$src" M="$src/bcmdhd" BCMDHD_ROOT="$src/bcmdhd" modules
    # shellcheck disable=SC2086 # one make variable per word
    $K -C "$src" M="$src/samsung-iommu" modules $_iommu_config
    # shellcheck disable=SC2086
    $K -C "$src" M="$src/modem" modules $_modem_config
    # shellcheck disable=SC2086
    $K -C "$src" M="$src/gps" modules $_gps_config
    for d in $_audio_dirs; do
        extra=""
        [ "$d" = aoc ] && extra="$src/trusty/Module.symvers $src/gsa/Module.symvers"
        # shellcheck disable=SC2086
        $K -C "$src" M="$src/$d" KBUILD_EXTRA_SYMBOLS="$extra" modules $_audio_config
    done
} > "$log" 2>&1 || { tail -40 "$log"; exit 1; }

rel=$($K -s kernelrelease)
stage=$work/stage
mkdir -p "$stage/DEBIAN" "$stage/usr/lib/linux-image-$rel" "$stage/boot"
$K INSTALL_MOD_PATH="$stage/usr" INSTALL_MOD_STRIP=1 modules_install >> "$log" 2>&1
for d in bcmdhd samsung-iommu modem gps $_audio_dirs; do
    $K -C "$src" M="$src/$d" INSTALL_MOD_PATH="$stage/usr" INSTALL_MOD_STRIP=1 modules_install >> "$log" 2>&1
done
rm -f "$stage/usr/lib/modules/$rel/build" "$stage/usr/lib/modules/$rel/source"
depmod -b "$stage/usr" "$rel"
cp arch/arm64/boot/Image.lz4 "$stage/boot/vmlinuz-$rel"
cp .config "$stage/boot/config-$rel"
cp arch/arm64/boot/dts/exynos/google/gs101-oriole.dtb "$stage/usr/lib/linux-image-$rel/"
mkdir -p "$stage/etc/modprobe.d"
# As upstream: Google's bcmdhd drives the Wi-Fi, not brcmfmac; the modem
# driver is loaded by the modem service once it exists.
printf 'blacklist brcmfmac\nblacklist cpif\n' > "$stage/etc/modprobe.d/gs101.conf"
# Debian's kernel hooks (initramfs-tools makes the initramfs from them), as
# linux-image packages run them.
for step in postinst postrm; do
    cat > "$stage/DEBIAN/$step" <<EOF
#!/bin/sh
set -e
[ -d /etc/kernel/$step.d ] && run-parts --report --exit-on-error --arg="$rel" --arg="/boot/vmlinuz-$rel" /etc/kernel/$step.d
exit 0
EOF
    chmod 755 "$stage/DEBIAN/$step"
done
cat > "$stage/DEBIAN/control" <<EOF
Package: linux-image-$rel
Version: $KERNEL_DEBVERSION
Architecture: arm64
Maintainer: Wild OS <dev@wildos.invalid>
Section: kernel
Priority: optional
Provides: linux-image, wildos-kernel-gs101
Description: Linux $rel for Google Tensor gs101 (Pixel 6)
 M8's gs101-mainline tree with pixel6-mainline-nura's patches, config and
 out-of-tree drivers (bcmdhd, samsung-iommu, cpif, bcm47765, trusty, gsa,
 aoc, cs35l41dna), plus Wild OS's options.
EOF
dpkg-deb --root-owner-group -Zxz -b "$stage" "$out/linux-image-${rel}_${KERNEL_DEBVERSION}_arm64.deb" >/dev/null

rm -f "$out"/*.deb.old
cp arch/arm64/boot/Image.lz4 "$out/"
cp arch/arm64/boot/dts/exynos/google/gs101-oriole.dtb "$out/"
echo "$rel" > "$out/kernelrelease"
ls -la "$out"
