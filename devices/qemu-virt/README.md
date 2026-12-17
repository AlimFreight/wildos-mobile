# QEMU virtual phone (qemu-virt)

Development and CI target. An aarch64 `virt` machine with:

- Debian's generic `linux-image-arm64` kernel, loaded by QEMU directly with
  its initramfs and command line (exported next to the image at build time),
  so the boot looks like a phone's: no firmware or bootloader screens
- a 720 x 1440 virtio GPU, shown at scale 2 (360 points wide, like a phone)
- virtio tablet and keyboard, user-mode networking
- a serial console on ttyAMA0 for automated boot tests

No modem, camera or sensors. Build with `tools/build.sh image`, boot with
`tools/build.sh run`.

Kernel updates installed inside the VM do not take effect, because QEMU
boots the kernel exported at build time; rebuild the image instead.
