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

- **No panel.** Our patch
  `kernel/sdm845/patches/linux-7.3-sdm845/0009` adds it: the Samsung
  S6E3HA8 driver learns the Pixel 3 XL's start-up commands and brightness
  (DCS, 0 to 1023), taken from Google's
  `dsi-panel-s6e3ha8-dsc-wqhd-cmd.dtsi`, and the dts enables MDSS and DSI.
  The bootloader's `simple-framebuffer` is disabled: with both displays
  present the unlock screen opens the framebuffer and goes black when msm
  takes over. `dispcc_sdm845` must be in the initramfs or msm never probes.
- **No touchscreen.** Our patch
  `kernel/sdm845/patches/linux-7.3-sdm845/0008` adds it from Google's
  `sdm845-c1-touch.dtsi`: a Samsung S6SY761 (`samsung,s6sy761`, driver
  `s6sy761`) at 0x48 on i2c2, interrupt GPIO 125. Reset (GPIO 99) and the
  AP/sensor-hub switch (GPIO 136) are held high by GPIO hogs, since the
  mainline driver drives neither. The chip keeps its firmware in flash.
  `export-boot.sh` stops the build if the dtb has no `samsung,s6sy761`.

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
| Display | msm with the S6E3HA8 panel driver (patch 0009), brightness works |
| GPU | Adreno 630 through msm |
| Cameras | Both front IMX355 and the rear IMX363 (patch 0010) show and capture. No autofocus: nothing drives the focus motors, so pictures are soft. Saved rear photos have a green cast (below) |
| Touch | Works (patch 0008), about 120 reports a second |
| Wi-Fi, Bluetooth, USB, charging | Wi-Fi and USB work, Bluetooth finds devices |
| Everything else | As on the Pixel 3 (devices/google-blueline/README.md) |

## To test on a Pixel 3 XL

The Pixel 3 list, plus:

1. Picture at the PIN screen, and `/sys/class/backlight/ae94000.dsi.0`
   exists.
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
- **IPA (mobile data)**: on the bootloader's framebuffer the phone reset
  about two seconds after ModemManager set up the modem, with nothing in
  the log, so IPA was blacklisted. With msm driving the panel (patch 0009)
  the reset is gone: IPA sets up and the phone stays up. Why is not known.
  If it returns, `modprobe.blacklist=ipa` on the command line gets a
  usable phone back. Data itself is untested (no SIM).
- **GPU**: on the bootloader's framebuffer the compositor rendered on the
  CPU and the chip reached 80 °C. `msm.separate_gpu_kms=1` gave a render
  node as a stopgap; with the panel driver (patch 0009) it is not needed.
- If the very first start dies between choosing the PIN and the system
  coming up, the lock screen never learns the PIN. Zero the start of
  `userdata` and start again.

Seen working: display (framebuffer), touch, Wi-Fi, modem firmware and
ModemManager, ADSP/CDSP, sound, Bluetooth scanning, GPU rendering, camera
preview. Not checked yet: calls, SMS, suspend, RAUC update.
`bootmac-bluetooth.service` fails to set the Bluetooth address.

## Smoothness and open problems (2026-12-21)

The owner found the phone slow throughout and stopped the port there. What
was measured on the phone, for whoever picks it up:

- **Lost frames, fixed.** The kernel refused about 80 finished frames in two
  and a half minutes with EBUSY ("Atomic commit failed: Device or resource
  busy"). `kernel/sdm845/patches/linux-7.3-sdm845/0011` fixes it in the shared
  sdm845 kernel: none of about 7000 were refused afterwards. It did not
  change how the phone felt.
- **Not the cause:** the GPU's lowest speed (257 or 520 MHz, the same share
  of late frames), the animation scale in Developer options, touch (17 to
  60 ms from a first touch to a new picture in most samples). The
  `a6xx_gmu_init` "Mx Level 416 not found" errors at start are harmless on
  the Adreno 630.
- **Browser.** It has the most late frames, about 11% against 4% elsewhere,
  and shows artifacts while a page scrolls. Suspected, not proven:
  `apps/browser/qml/BrowserPage.qml` animates the page's margins with its
  bars, so the page is laid out again on every frame of that animation.
- **Memory.** With a few apps open 4 GB leaves 300 to 500 MB available, and
  wildos-perfd closes background apps.
- **Green rear photos.** White balance starts again when the camera changes
  to full size for a photo, and the burst is taken before it has settled
  (gains R 1.34 B 1.17, where the preview had settled at about R 1.7 B 1.45).
