#!/usr/bin/env bash
# Builds the 6T bring-up image for `fastboot boot`: an sdm845 kernel package
# (everything this needs is built in) with bringup/init, a static busybox
# and reboot-to as its ramdisk. Nothing is flashed. Runs in Linux with
# dtc, cpio and dpkg-deb (the build container after installing
# device-tree-compiler).
#
#   devices/oneplus-fajita/bringup/make-ramboot.sh <work-dir> [kernel.deb]
#
# Without a kernel package it uses Mobian's (downloaded and checked). The
# phone's bootloader only starts it with the active slot's dtbo erased
# (devices/oneplus-fajita/README.md).
set -euo pipefail

work=${1:?usage: make-ramboot.sh <work-dir> [kernel.deb]}
kdeb=${2:-}
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
mobian_deb=linux-image-6.12-sdm845_6.12.90-1_arm64.deb
mobian_sha=0172c202fd61c36b46bcc2442458d4a1600bc780266a85d5401ae8c0e9c97c9b
bbdeb=busybox-static_1.37.0-6+b9_arm64.deb
# fbcon=nodefer: the kernel defers its console until something draws, which
# leaves the screen black through the whole boot. panic=30 keeps a panic on
# the screen for 30 s, then restarts into the stock slot's fallback.
cmdline="console=ttyMSM0,115200 console=tty0 fbcon=nodefer ${FBFONT:+fbcon=font:$FBFONT }loglevel=${LOGLEVEL:-8} panic=${PANIC:-30} rdinit=/init"

mkdir -p "$work" && cd "$work"
if [ -z "$kdeb" ]; then
    [ -f "$mobian_deb" ] || curl -fsSLO "https://repo.mobian.org/pool/main/l/linux-6.12-sdm845/$mobian_deb"
    echo "$mobian_sha  $mobian_deb" | sha256sum -c --quiet
    kdeb=$mobian_deb
fi
[ -f "$bbdeb" ] || curl -fsSLO "https://deb.debian.org/debian/pool/main/b/busybox/$bbdeb"

rm -rf k bb root
dpkg-deb -x "$kdeb" k
dpkg-deb -x "$bbdeb" bb
vmlinuz=$(ls k/boot/vmlinuz-* | head -n1)
dtb=$(ls k/usr/lib/linux-image-*/qcom/sdm845-oneplus-fajita.dtb | head -n1)

mkdir -p root/bin
cp bb/usr/bin/busybox root/bin/busybox
cp "$repo/build/kernel/reboot-to-arm64" root/bin/reboot-to
# Kernels that build the storage and USB drivers as modules (Mobian's 7.x)
# get those and what they depend on, decompressed, with the order init
# loads them in (dependencies first).
mods=$(ls -d k/lib/modules/* 2>/dev/null | head -n1)
if [ -n "$mods" ]; then
    : > root/modules.order
    want="ufs-qcom dwc3-qcom sd_mod libcomposite usb_f_acm u_serial phy-qcom-qusb2 phy-qcom-qmp-ufs"
    add() {
        local rel=$1 dep
        if grep -qxF "$rel" root/modules.order; then return 0; fi
        for dep in $(sed -n "s|^$rel: *||p" "$mods/modules.dep"); do add "$dep"; done
        echo "$rel" >> root/modules.order
    }
    for m in $want; do
        rel=$(grep -E "/${m//_/[-_]}\.ko(\.xz|\.zst|\.gz)?:" "$mods/modules.dep" | head -n1 | cut -d: -f1 || true)
        if [ -n "$rel" ]; then add "$rel"; fi
    done
    mkdir -p root/lib/modules
    while read -r rel; do
        f=root/lib/modules/$(basename "${rel%.xz}")
        case $rel in *.xz) xz -dc "$mods/$rel" > "$f" ;; *) cp "$mods/$rel" "$f" ;; esac
    done < root/modules.order
    sed -i 's|.*/||; s|\.xz$||' root/modules.order
fi
tr -d '\r' < "$here/init" > root/init
chmod 755 root/init root/bin/busybox root/bin/reboot-to
(cd root && find . | LC_ALL=C sort | cpio -o -H newc -R 0:0 --quiet | gzip -9) > ramdisk.cpio.gz

# The mainline tree has no node for the bootloader's splash framebuffer;
# fb.dtso adds it, so the console shows from the first second.
# Trees from 7.x have that node already (and reserve the memory): adding
# a second one stops the kernel before it logs anything.
if dtc -q -I dtb -O dts "$dtb" | grep -q 'simple-framebuffer'; then
    cp "$dtb" fajita-fb.dtb
else
    cpp -nostdinc -undef -x assembler-with-cpp -P "$here/fb.dtso" > fb.pre.dtso
    dtc -q -@ -I dts -O dtb -o fb.dtbo fb.pre.dtso
    fdtoverlay -i "$dtb" -o fajita-fb.dtb fb.dtbo
fi
cat "$vmlinuz" fajita-fb.dtb > kernel-dtb
python3 "$here/mkboot.py" kernel-dtb ramdisk.cpio.gz "$cmdline" fajita-rb.img
echo "kernel: $vmlinuz"
sha256sum fajita-rb.img
