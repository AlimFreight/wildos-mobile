# Google Pixel 3 XL (crosshatch)

Bring-up, built from the Pixel 3 port (devices/google-blueline). The two
phones share the Snapdragon 845, the board configuration (LineageOS
`android_device_google_crosshatch` builds both), the partition sizes, the
vendor firmware and the Qualcomm services. They differ in the screen, the
touch controller and the battery.

Read devices/google-blueline/README.md first: "Before installing",
"Partitions and slots" and "Firmware" apply here unchanged, with
crosshatch for blueline. The last factory image is
`crosshatch-sp1a.210812.016.c2-factory-27f59137.zip` (12.0.0,
SP1A.210812.016.C2), SHA-256
`27f59137f9802f6913f92d820bb0cbd80793f6e4a80c5f05e1242810903d4aea`.

## Kernel

`qcom/sdm845-google-crosshatch.dtb`. Upstream's tree for the XL has:

- **No panel driver yet.** MDSS and the display clock controller are
  disabled, so the screen is the framebuffer the bootloader leaves behind
  (`simple-framebuffer`, driven by simpledrm). Expect no brightness control
  and no screen-off. The XL's Samsung AMB630QY01 panel (an S6E3HA8 driver
  chip) went into the qcom tree in December 2026; move to it once our
  kernel carries it.
- **No touchscreen.** Our patch
  `kernel/sdm845/patches/linux-7.3-sdm845/0008` adds it from Google's
  `sdm845-c1-touch.dtsi`: a Samsung S6SY761 (`samsung,s6sy761`, driver
  `s6sy761`) at 0x48 on i2c2, interrupt GPIO 125. Reset (GPIO 99) and the
  AP/sensor-hub switch (GPIO 136) are held high by GPIO hogs, since the
  mainline driver drives neither. The chip keeps its firmware in flash.
  `export-boot.sh` stops the build if the dtb has no `samsung,s6sy761`.

The GPU has no display to attach to, so the command line sets
`msm.separate_gpu_kms=1`: msm then offers the Adreno 630 as a render-only
device beside simpledrm.

## Firmware

droid-juicer has no config for crosshatch, so the overlay ships
`/usr/share/droid-juicer/configs/google,crosshatch.toml`: droid-juicer's
`google,blueline.toml` without the Pixel 3's touch firmware. The common
device tree asks for `qcom/sdm845/Google/blueline/*.mbn` on both phones,
and `crosshatch-firmware-links` links them there. Wi-Fi's board data is
`Google_crosshatch`.

## What to expect

| Part | State |
|---|---|
| Display | Bootloader framebuffer: picture, no brightness or screen-off |
| GPU | Render-only (msm.separate_gpu_kms) |
| Touch | Expected to work (patch 0008) |
| Wi-Fi, Bluetooth, USB, charging | Expected to work |
| Everything else | As on the Pixel 3 (devices/google-blueline/README.md) |

## To test on a Pixel 3 XL

The Pixel 3 list, plus:

1. Picture at the PIN screen, and `cat /sys/class/drm/card*/device/uevent`
   shows simpledrm.
2. `dmesg | grep -i s6sy761` and touch at the PIN screen.
3. `ls /dev/dri/`: a renderD node from msm.

## What the first install on real hardware showed (2026-12-19)

Tested on a Pixel 3 XL coming from LineageOS 22.2, bootloader
b1c1-0.4-7617406.

- **The bootloader refuses `fastboot flash system_a`** ("should be flashed
  in fastbootd") and `fastboot boot`. The generated `flash-all.sh` stops
  there. What worked: flash `boot_a`/`boot_b` with fastboot, then write
  `system_a`/`system_b` from a root shell on the phone with `dd`. A
  development image has that shell on its first USB serial port while the
  phone waits at the PIN pad; a custom recovery with `adb` works too.
- **Vendor firmware.** Android 10 and later keep `vendor` inside a
  retrofit super partition whose metadata sits at the start of `system_a`,
  which Wild OS overwrites. Write Google's unsparsed `vendor.img` (from the
  Android 12 factory image) to the physical `vendor_a` partition the same
  way; droid-juicer then copies the Wi-Fi, modem, DSP, GPU and Bluetooth
  firmware on the first start and restarts the phone once.
- **`console=null`.** The bootloader appends it; the kernel needs
  `CONFIG_NULL_TTY=y` or udev dies in the initramfs and the phone loops.
- **Mobile data (IPA) is off**: `modprobe.blacklist=ipa`. With the driver
  loaded the phone resets about two seconds after ModemManager sets up the
  modem, with nothing in the log. Calls and SMS do not use it.
- **GPU**: `msm.separate_gpu_kms=1` gives a render node while the display
  stays on the bootloader's framebuffer (GL_RENDERER FD630). Without it the
  compositor renders on the CPU and the chip reaches 80 °C.
- If the very first start dies between choosing the PIN and the system
  coming up, the lock screen never learns the PIN. Zero the start of
  `userdata` and start again.

Seen working: display (framebuffer), touch, Wi-Fi, modem firmware and
ModemManager, ADSP/CDSP, Bluetooth firmware load, GPU rendering, camera
preview. Not checked yet: calls, SMS, audio, brightness, suspend, RAUC
update. `bootmac-bluetooth.service` fails to set the Bluetooth address.
