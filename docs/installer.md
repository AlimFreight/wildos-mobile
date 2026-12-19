# Web installer

A page that puts Wild OS on a phone from the browser, the way GrapheneOS's
web installer does: plug the phone in, press the buttons the page asks for,
and it unlocks, downloads, verifies and flashes. No Android SDK, no
fastboot binaries, no command line. A command line installer ships from
the same release for people who want one.

## How it works

The page speaks fastboot to the phone's bootloader over **WebUSB**. The
protocol is small (getvar, download, flash, erase, reboot, set_active,
flashing unlock) and there is a maintained JavaScript implementation,
fastboot.js (kdrag0n, MIT), which handles sparse images and the device's
download size limit. We vendor it, pinned, and serve it ourselves.

WebUSB exists in Chromium browsers only: Chrome, Edge, Brave, Vivaldi, on
Windows, macOS, Linux, ChromeOS and Android. Firefox and Safari do not have
it and will not. The page says so up front and points those users at the
command line installer.

## The release it installs

Each system release already produces a boot image and a system image per
device (docs/updates.md). The installer needs one more artifact per device,
the **factory bundle**:

```
wildos-oneplus-fajita-<version>.zip
  manifest.json      device, version, partitions, sizes, sha256 of each image
  manifest.json.sig  signed with the release key (the same one RAUC trusts)
  boot.img
  system.img         erofs plus verity tree, sparse
  helper.img         the install helper boot image (below)
  flash-all.sh, flash-all.bat   the command line installer
```

tools/wild-release builds it next to the RAUC bundle, and it goes to the
same static server (R2) under the device's directory. The page verifies the
manifest signature in the browser with WebCrypto against a public key built
into the page, then checks every image's sha256 before sending a byte. The
download is kept in the browser's private file storage (OPFS), so a second
attempt does not download it again and a 3 GB image never sits in memory.

## The steps the page walks through

1. **Before you start.** Supported phone, Chromium browser, a data cable,
   phone charged. On Windows, the fastboot driver: Windows Update offers
   Google's driver once the phone is in fastboot mode; the page shows where.
   On Linux, a udev rule the page shows to copy.
2. **On the phone, in Android.** Developer options, OEM unlocking on, then
   power off and hold Volume Up and Power for fastboot mode.
3. **Connect.** The browser's device picker; the page reads `product`,
   `unlocked`, `current-slot` and `max-download-size` and refuses anything
   that is not a supported device.
4. **Unlock.** `flashing unlock` (or `oem unlock` on bootloaders that only
   know that), then the phone asks for confirmation with its volume keys.
   This wipes the phone; the page says so twice.
5. **Firmware check.** See "The 6T's second slot" below. Only after it
   passes does anything get written.
6. **Download and verify** the factory bundle.
7. **Flash.** The steps in the signed manifest after the helper: boot.img
   to `boot_a` and `boot_b`, system.img (Android sparse) to `system_a` and
   `system_b`, erase `userdata`, `set_active a`. Progress per partition.
8. **Reboot.** First start encrypts `userdata` and asks for a new PIN
   (docs/updates.md), so the page's last screen tells the person what they
   will see.

Every step reads the phone's state before it acts, so closing the tab and
starting again picks up where it stopped.

## The 6T's second slot

`qbootctl -s` flips every firmware partition's slot, and if slot B's
firmware is older than A's the phone can hard-brick on the first update
(devices/oneplus-fajita/README.md). fastboot cannot read firmware versions,
and we should not redistribute OnePlus firmware.

So the installer boots a small **install helper** into RAM with
`fastboot boot helper-<slot>.img` (devices/oneplus-fajita/helper). It is
our kernel and a tiny initramfs that:

- refuses anything but a 6T (`androidboot.project_name` 18801 or 18811:
  fastboot calls the 6 and the 6T both `sdm845`);
- compares every A/B firmware partition (abl, aop, bluetooth, cmnlib,
  cmnlib64, devcfg, dsp, fw_*, hyp, keymaster, LOGO, mdtp, mdtpsecapp,
  modem, qupfw, storsec, tz, xbl, xbl_config) between the slot the phone
  was running and the other one, copies the ones that differ (the
  person's own firmware, nothing downloaded), then reads both back and
  compares;
- shows its log on the screen and restarts into fastboot, which is how the
  page and flash-all know it finished. On any failure it stays on the
  screen and never touches the running slot.

Right before the helper, the installers run `set_active` on the slot the
phone already runs. The bootloader boots an image from RAM only on a slot
it would start anyway: a slot marked unbootable, or one out of tries after
a first start that kept restarting, makes `fastboot boot` answer
"Failed to load/authenticate boot image: Load Error", and it falls back to
the other slot only if that one has started successfully before, which a
phone mid-install never has (#270). `set_active` on the same slot gives it
its tries back and clears the mark without switching any partition.

The running slot goes in the helper's command line (`wildos.fwsrc=a|b`);
the release carries `helper-a.img` and `helper-b.img`, made by
tools/wild-release from one image. Before the helper, `dtbo_a` and
`dtbo_b` are erased: the bootloader merges dtbo into whatever device tree
it starts and then refuses a mainline kernel, the helper's included, and
mainline never uses it. That is also when the stock system stops
starting, so it happens only after the unlock.

The page refuses to continue if the phone is not on the last OxygenOS 11
firmware, since that is what the kernel and LineageOS's install notes
assume, and tells the person how to update in OxygenOS first.

The helper is also how later checks get done without writing anything:
battery level, UFS health, the LUN map we have not confirmed yet.

## No relocking

Decided 2026-12-04: the installer never locks the bootloader, on any
phone. There is no lock step in the page or the scripts.

## The page itself

- Static, one origin, no third party scripts, fonts or analytics. A strict
  Content Security Policy; the WebUSB permission policy limited to self.
- Served at `/install`, and per device at `/install/oneplus-fajita`;
  no `.html` addresses anywhere.
- The release public key and the list of supported devices are built into
  the page at build time. The page's own source is in this repo
  (`installer/`), built reproducibly, and its hash is published with each
  release so anyone can check what they ran.
- Wild OS's look, the same type and colours as the boot animation and the
  shell.

## Testing

- **Unit:** the step machine against a fake fastboot transport that
  records commands and answers like a 6T (locked, unlocked, slot B
  stale, cable pulled mid-flash, wrong device). Playwright drives the page
  through each path.
- **Command line installer:** the same fake device, from the scripts.
- **Real phone:** a 6T end to end from stock OxygenOS 11, then the steps in
  devices/oneplus-fajita/README.md. Nothing ships until that passes on two
  phones, one with slot B deliberately stale.

## Build order

1. Factory bundle in tools/wild-release, with `flash-all.sh` and
   `flash-all.bat` written from the same step list as manifest.json.
   Done 2026-12-04.
2. The install helper image and its firmware check and copy, tested on a
   6T from the command line (`fastboot boot`). Built 2026-12-04.
3. The page (installer/, built by installer/build.sh): step machine,
   fastboot.js 1.1.3 (vendored, MIT), signature check (P-256, the release
   key in config.js), streaming SHA-256, OPFS cache. Built 2026-12-04;
   fake transport tests still to write.
4. Hosting on R2 behind the same domain as the update server.
5. A real 6T end to end, then the OnePlus 6 (enchilada), which shares the
   partition table.
