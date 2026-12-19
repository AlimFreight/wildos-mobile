# OnePlus 6T (fajita)

First real device, planned for M5. Kernel: our sdm845 kernel
(`linux-image-6.12-sdm845-wildos`, D51). Flashing: fastboot, from a script
in `tools/` that asks before touching any partition. The image recipe for
this device does not build yet.

Before the first flash, read docs/device-bringup.md: the Pixel 6 bring-up's
lessons, with what to check on this phone's Qualcomm bootloader.

## Partitions and slots (docs/updates.md)

Wild OS uses the phone's own Android A/B partitions, under their own names,
so the bootloader, fastboot and the slot bits work as they do for Android.

| Wild OS | Partition | Size | Where |
|---|---|---|---|
| boot image, slot A / B | `boot_a`, `boot_b` | 64 MiB each (67108864) | LUN not confirmed (see below) |
| system image, slot A / B | `system_a`, `system_b` | 2.79 GiB each (2998927360) | LUN 0, `/dev/sda13` and `/dev/sda14` |
| data (LUKS2, the root) | `userdata` | the rest of LUN 0: about 110 GiB on a 128 GB phone | LUN 0, `/dev/sda17` |
| not used | `vendor_a/b` (1 GiB), `dtbo_a/b` (8 MiB, erased for mainline), `vbmeta_a/b` | | |

Sources:

- Sizes: LineageOS `android_device_oneplus_sdm845-common`, branch
  lineage-23.2, `BoardConfigCommon.mk`: `BOARD_BOOTIMAGE_PARTITION_SIZE :=
  67108864`, `BOARD_SYSTEMIMAGE_PARTITION_SIZE := 2998927360`,
  `BOARD_VENDORIMAGE_PARTITION_SIZE := 1073741824`,
  `BOARD_DTBOIMG_PARTITION_SIZE := 8388608`, `BOARD_USERDATAIMAGE_PARTITION_SIZE
  := 118112366592` (a build limit; the real size depends on the model).
  `AB_OTA_PARTITIONS = boot dtbo system vbmeta vendor`; no dynamic
  partitions; boot image header version 1 for Android, page size 4096.
- LUN 0 numbering: a published `sgdisk -p` of a OnePlus 6 (same table as
  the 6T, 4096-byte sectors): system_a is sda13 and its size times 4096 is
  exactly 2998927360; userdata is sda17 on both phones (Jumpdrive's
  `EMMC=/dev/sda17` for enchilada and fajita).
- Not confirmed from any source: which LUN holds `boot_a`/`boot_b`,
  `vendor` and `dtbo`. Wild OS never needs the number: everything goes by
  `/dev/disk/by-partlabel/`.

The system image must fit 2998927360 bytes with its hash tree. The qemu-x86
image's is about 1 GB, so there is room, but tools/wild-release checks it
against DEVICE_SYSTEM_SIZE on every build.

## How others use these partitions

- **postmarketOS** (pmaports `device-oneplus-fajita`): fastboot flashing,
  boot image header v0 (`mkbootimg --base 0x0 --kernel_offset 0x8000
  --ramdisk_offset 0x01000000 --second_offset 0x00f00000 --tags_offset
  0x100 --pagesize 4096`, the DTB appended to the kernel). The kernel goes
  to `boot`, and the root image to `userdata`, with its own partition table
  inside (pmOS_boot and pmOS_root). It ships qbootctl and runs `qbootctl
  -m` at every start, because otherwise "after ~7 reboots A/B devices
  automatically switch to the inactive slot". system_a/b are unused.
- **Mobian** (mobian-recipes, `devices/qcom/bootloader.sh`,
  `configs/sdm845.toml`): the same mkbootimg arguments (header v0, kernel
  and DTB joined), the root on `userdata`, `mobile.root=` on the command
  line. `qcom-phone-utils` depends on qbootctl; its kernel hook writes the
  boot image to the *current* slot only (`qbootctl -x`), and Debian's
  `qbootctl.service` runs `qbootctl -m` after `boot-complete.target`.
  wildos-mobile-update masks that unit: only our health check marks a slot.

Neither uses the second slot, so the A/B scheme here is new ground on this
phone.

## Slot bits and the bootloader

From qbootctl 0.2.2 (github.com/linux-msm/qbootctl) and Qualcomm's ABL
source (CodeLinaro `clo/la/abl/tianocore/edk2`, branches LA.UM.7.3.c25 and
LA.UM.8.3.c25, `PartitionTableUpdate.c`, `UpdateCmdLine.c`):

- Byte 6 of each `boot_X` GPT attribute field: bits 48 and 49 priority, 50
  active, 51 to 53 tries left, 54 successful, 55 unbootable.
- ABL boots the active slot with the highest priority. Successful: boot.
  Not successful with tries left: spend one, boot. No tries, or unbootable:
  mark it unbootable and switch to the other slot **only if that one is
  successful and bootable**, else fail to fastboot.
- `fastboot boot` goes through the same check: with no slot it would start
  (say A unbootable with 0 tries, B never successful), it fails with
  "Failed to load/authenticate boot image: Load Error", whatever the
  image. `fastboot set_active` on the current slot clears unbootable
  and gives back the tries, which fixes it (#270).
- `qbootctl -s X` makes X active with priority 3 and **one try** (it writes
  0x0F to the byte), updates the slot attributes of every A/B partition
  (abl, aop, tz, ..., boot, system, vendor, modem), swaps their type GUIDs,
  and switches the UFS boot LUN for xbl through `/dev/bsg/ufs-bsg0` (the
  kernel needs UFS BSG support, and qbootctl refuses to run without it).
  ABL refuses to boot if the boot LUN does not match the slot.
- `qbootctl -m X` sets successful (not the tries); `-u X` sets unbootable.
- ABL appends ` androidboot.slot_suffix=_a`, ` skip_initramfs` and
  ` rootwait ro init=/init` after the boot image's command line (per the
  CAF source; OnePlus's binary may differ). Wild OS reads the slot from the
  suffix, remounts the data partition read-write itself (the appended `ro`
  wins over our `rw`), and initramfs-tools falls back to /sbin/init when
  /init does not exist. Mainline ignores `skip_initramfs`.

The device's `slot.conf` is `SLOT_BACKEND=qcom`: `/usr/lib/wildos/update/slot`
hands every change to `qcom-gpt`, which does what ABL does on `fastboot
set_active`. The slot bits live in boot_a/boot_b's GPT attributes, and every
partition of the slot not in use has its type GUID replaced by
`77036cd4-03d5-42bb-8ed1-37e5a88baa34`, on LUN0 (system, odm) and LUN4 (the
rest) alike. Bits and types that disagree leave ABL unable to load either
boot partition ("Failed to load/authenticate boot image: Device Error", seen
2026-12-07 after a slot change that set the bits only). `qcom-gpt check`
reports any partition whose type does not match the active slot.

## Before switching slots: the same firmware on both

`qbootctl -s` flips every A/B firmware partition's slot along with boot and
system, but copies nothing. If slot B's firmware (xbl, abl, tz, modem, and
the rest) is missing or older than A's, starting B can fail or hard-brick
the phone. LineageOS's install guide for fajita requires OxygenOS 11 and
flashes every firmware partition with `--slot=all`; Mobile NixOS and
LineageOS's general A/B notes say the same ("only one slot that works"
otherwise). Before Wild OS goes on a 6T, both slots must carry the same
OxygenOS 11 firmware. The flashing script must check this.

## Relocking

Some 6T bootloader versions accept a custom AVB key (`fastboot flash
avb_custom_key pkmd.bin`, then `fastboot oem lock`); others refuse, and
relocking has bricked phones (avbroot issue 299, an XDA guide for LineageOS
on the 6T). Until that is proven on the bootloader versions we support, the
6T runs unlocked: the boot image (and with it the system image's root hash)
is not checked by the bootloader, so dm-verity protects against changes to
the system partition, not against someone who can flash a new boot image.

## To test on the 6T

Each of these is a command to run on a 6T with Wild OS flashed to slot A
and both slots on the same firmware; none of it can be checked in the VM.

1. The bits as Wild OS reads them, against qbootctl's view:
   `sudo /usr/lib/wildos/update/slot info` and `qbootctl` (no arguments).
2. The command line ABL passes: `cat /proc/cmdline` (look for
   `androidboot.slot_suffix=_a`, `ro`, `init=/init`, `root=`).
3. UFS BSG for the boot LUN switch: `ls /dev/bsg/ufs-bsg0` (if missing, the
   kernel needs `CONFIG_SCSI_UFS_BSG=y`).
4. NBD for streamed updates: `modprobe nbd && ls /dev/nbd0` (our kernel
   needs `CONFIG_BLK_DEV_NBD=m`, kernel/wildos-base.config).
5. An update end to end, with the phone on USB and the update directory
   served from a PC on the same network (`/etc/wildos/update.conf` with
   `SERVER=http://PC:8780/oneplus-fajita`):
   `wild-update check`, `wild-update download`, `qbootctl` (B active, one
   try), `systemctl reboot`, then `qbootctl` again (B successful) and
   `journalctl -b -u wildos-boot-health -u wildos-boot-good`.
6. Rollback: install a release whose shell does not start (as
   tests/emu/system-update.py makes one), restart, and check the phone is
   back on A with B unbootable: `qbootctl`, `wild-update status`.
7. Time from power key to lock screen on the first start of a new slot, and
   the download size and time of a real update over Wi-Fi.
8. Done (wildos-mobile-update 0.1.12): /usr/lib/firmware/updates, where
   droid-juicer writes and the kernel looks first, is
   /var/lib/wildos/firmware on the data partition, bound there by the
   initramfs. Before that, a development install kept the firmware in its
   per-release /usr overlay, which the next release deletes: the GPU had
   no zap shader, the session could not start and boot-health restarted
   the phone (2026-12-09).
