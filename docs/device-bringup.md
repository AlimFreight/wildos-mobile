# Bringing up a new phone

What the Pixel 6 (devices/google-oriole) taught us on 2026-11-23, written
for the next phone, the OnePlus 6T first. Each point is something that cost
hours because it failed silently.

## Before anything is flashed

- **Back up every partition a factory image cannot restore**, hash-checked,
  off the phone: `tools/capture/backup-partitions.sh` (it skips the big
  system and data partitions and the whole-disk entries some phones list by
  name). On the 6T that means persist, modemst1/2, fsg, and the boot LUNs.
- **Check both slots' bootloaders are the same version** before switching
  slots. A slot with an older bootloader can trip anti-rollback after a
  fallback.
- **Have the way back ready**: the factory image, a restore script that
  refuses an older bootloader, and the forced-reset button combination
  tested once while nothing is at stake. On the Pixel the reset needs USB
  unplugged and a hold of well over 30 seconds.
- **Bring up on the inactive slot**, keeping the stock OS on the other, and
  write only that slot's boot partitions (`flash-slot.ps1`).

## See what happens, every time

A boot that dies before USB comes up tells you nothing unless you planned
for it. In order of usefulness:

1. **The kernel log on the screen from the first second.** Enable the
   bootloader's framebuffer (simple-framebuffer in the device tree, often
   shipped `status = "disabled"` by downstream projects that use the full
   display driver), build simpledrm in, and turn off fbcon's deferred
   takeover. Boot with `console=tty0 panic=0`, so a panic stays on screen.
2. **A USB serial shell and a live kernel log on a second port**, brought
   up before any module loads (`bringup/init`, `logcap.ps1`). The log
   reaches the PC even when the phone hard-resets and pstore is lost.
3. **pstore/ramoops**, read from the stock OS after a fallback. Only works
   if both kernels use the same ramoops layout; a mainline kernel with a
   different one leaves the stock OS an empty /sys/fs/pstore.

## The bootloader's silent rules

Each of these made the bootloader refuse an image without saying so
(`fastboot boot` returned OKAY and the phone stayed in the bootloader, or a
flashed slot fell back to the other one).

| Rule | Pixel 6 (Google ABL) | Check on the 6T (Qualcomm ABL) |
|---|---|---|
| Image needs an AVB footer | Yes, even unlocked: `avbtool add_hash_footer` (algorithm NONE is fine) on boot and vendor_boot | Probably not for header v0/v2 boot images; check `fastboot boot` of an unfootered image first |
| Device tree picked by an ID in the root node | `soc_id = <0x09845000 0>` / `<0x09845001 0>`; vendor_boot carries one tree per ID (`bringup/abl-dtb.py`) | `qcom,msm-id` and `qcom,board-id`; mainline sdm845 trees for the 6T already carry them, verify they match the phone |
| Stock overlay merged onto whatever tree boots | dtbo: stock overlay needs `__symbols__` the mainline tree lacks; erase `dtbo_X` for the mainline slot | dtbo: postmarketOS erases or leaves it empty for sdm845; do the same |
| vendor_boot layout | Header v4, page 2048, ramdisk as a typed platform fragment, bootconfig section, as `unpack_bootimg --format mkbootimg` shows for the stock image | The 6T has no vendor_boot (header v0/v1 boot with an appended dtb) |
| Kernel compression | LZ4 legacy (`Image.lz4`), as stock | gzip is accepted on sdm845 (postmarketOS uses Image.gz-dtb) |
| Kernel needs firmware memory carve-outs | Unconfirmed on the Pixel; M8's U-Boot copies them from the stock tree | Mainline sdm845 trees describe them; nothing to copy |

Rule of thumb: run `unpack_bootimg --format mkbootimg` on the stock boot,
vendor_boot and dtb images and copy every field you are not deliberately
changing.

## Google's GKI kernel, for captures

The stock kernel boots our own init from RAM (`make-ramboot.sh`), useful for
capturing how Android drives the hardware. It cannot run Wild OS: no
devtmpfs, no fhandle (systemd needs both). Also: insmod does not apply
`module.param=` from the command line, one-at-a-time loading needs
`deferred_probe_timeout=120`, the hardware watchdogs must be fed, and the
display driver drops the blue channel of XRGB8888. Details in
devices/google-oriole/README.md.
