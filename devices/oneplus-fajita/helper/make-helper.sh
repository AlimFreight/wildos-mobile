#!/usr/bin/env bash
# Builds the install helper's boot image (helper/init on our sdm845 kernel)
# for the factory bundle. The installer puts the source slot into its
# command line (wildos.fwsrc=a|b) before sending it with `fastboot boot`,
# so the command line ends with a placeholder of the same length.
#
#   devices/oneplus-fajita/helper/make-helper.sh <kernel.deb> <out.img>
#
# Runs in the build container (needs dtc, cpio, dpkg-deb; busybox-static
# is fetched from Debian).
set -euo pipefail

kdeb=$(realpath "${1:?usage: make-helper.sh <kernel.deb> <out.img>}")
out=$(realpath -m "${2:?usage: make-helper.sh <kernel.deb> <out.img>}")
here=$(cd "$(dirname "$0")" && pwd)
bringup=$here/../bringup
repo=$(cd "$here/../../.." && pwd)
bbdeb=busybox-static_1.37.0-6+b9_arm64.deb
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

curl -fsSLO "https://deb.debian.org/debian/pool/main/b/busybox/$bbdeb"
dpkg-deb -x "$kdeb" k
dpkg-deb -x "$bbdeb" bb
vmlinuz=$(ls k/boot/vmlinuz-* | head -n1)
dtb=$(ls k/usr/lib/linux-image-*/qcom/sdm845-oneplus-fajita.dtb | head -n1)

[ -x "$repo/build/kernel/reboot-to-arm64" ] ||
    aarch64-linux-gnu-gcc -static -Os -s -o "$repo/build/kernel/reboot-to-arm64" "$bringup/reboot-to.c"
mkdir -p root/bin
cp bb/usr/bin/busybox root/bin/busybox
cp "$repo/build/kernel/reboot-to-arm64" root/bin/reboot-to
tr -d '\r' < "$here/init" > root/init
chmod 755 root/init root/bin/busybox root/bin/reboot-to
(cd root && find . | LC_ALL=C sort | cpio -o -H newc -R 0:0 --quiet | gzip -9) > ramdisk.cpio.gz

# The log shows on the screen through the bootloader's splash framebuffer.
cpp -nostdinc -undef -x assembler-with-cpp -P "$bringup/fb.dtso" > fb.pre.dtso
dtc -q -@ -I dts -O dtb -o fb.dtbo fb.pre.dtso
fdtoverlay -i "$dtb" -o fajita-fb.dtb fb.dtbo
cat "$vmlinuz" fajita-fb.dtb > kernel-dtb

python3 "$bringup/mkboot.py" kernel-dtb ramdisk.cpio.gz \
    "console=tty0 fbcon=nodefer loglevel=4 rdinit=/init wildos.fwsrc=x" "$out"
sha256sum "$out"
