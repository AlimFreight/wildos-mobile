#!/bin/sh
# Copies the boot files out of the build for tools/wild-release (the kernel,
# initramfs and command line that go into the boot image) and for
# tools/run-qemu.sh (the bootloader QEMU starts: the same kernel with the
# bootloader's initramfs, image/qemu-bootloader).
set -e
image="$1"
kernel="$(find "$ROOTDIR/boot" -maxdepth 1 -name 'vmlinuz-*' | sort -V | tail -n1)"
initrd="$(find "$ROOTDIR/boot" -maxdepth 1 -name 'initrd.img-*' | sort -V | tail -n1)"
cp "$kernel" "$ARTIFACTDIR/$image.vmlinuz"
cp "$initrd" "$ARTIFACTDIR/$image.boot-initrd"
cp "$ROOTDIR/boot/cmdline.txt" "$ARTIFACTDIR/$image.boot-cmdline"
mv "$ROOTDIR/var/tmp/wildos-bootloader.initrd" "$ARTIFACTDIR/$image.initrd"
# The bootloader's own kernel keeps the crash log region (write-cmdline.sh)
# free, so a panic's record survives into the next start.
echo "console=ttyS0,115200 quiet loglevel=1 panic=10 memmap=1M\$0x30000000" > "$ARTIFACTDIR/$image.cmdline"
