# Pixel 6 GPS (phone issue 15)

Research and a bring-up kit, prepared 2026-11-25 with the phone away. Nothing
here has run on the phone yet.

## Short answer

GPS on this phone is already solved in the open. pixel6-mainline-nura, the
project whose kernel patches and config we build on (kernel/gs101), ships
`bcm4776-gnssd`: a GPL-3.0 daemon of about 1,800 lines of C that replaces
Broadcom's `lhd` and `gpsd`. It boots the chip, starts the chip's own
position engine and serves NMEA on `/run/gnss-share.sock`, which geoclue
reads through `[network-nmea] nmea-socket=`. Its README reports cold fixes
in 30 to 65 s outdoors on oriole. The kernel side it needs (nura patches
0028 to 0031) is already in our kernel, because kernel/gs101/build.sh applies
every nura patch at the pinned commit `a74e18d`.

The route is: firmware from our own factory image, nura's daemon built from
the same pinned commit, a socket unit, one geoclue drop-in. No Broadcom code
runs on the phone, only the chip's firmware.

Confidence: high. Same kernel commit, same daemon, same chip, and the
firmware cut from our exact build (CP3A.261005.002.A1) is the same ESW
version nura uses (`4776_A0@543153_4776_A0`). What is unproven is only our
side: that the bcm47765 device binds on Wild OS with the same SPI bus
number, CS GPIO and supplies, and that trixie's geoclue takes the socket.

## The hardware

| What | Evidence |
|---|---|
| Chip is a BCM4776 A0, not a 4775 | `SensorHub.patch` header: `<AsicVersion=0x004776A0>`, `<Name=./bin/SensorHub_A0>`. The device tree still says `ssp-spi,bcm4775`; gps.xml says `RfType="GL_RF_4776_BRCM"` |
| Bus | SPI, `spi5.0` on Android (`10940000.spi`), `spi_5` node, `spi10.0` on mainline (nura 0029 text and the daemon's default) |
| Lines | nstandby gpio-115 (gpp0-2), host-req gpa6-4 (pin 49), mcu-req gpp1-1, mcu-resp gpp0-0 (inventory/power/pinmux.txt, gpio.txt) |
| PPS | `bbd_pps` on gpio-169, module `bbd_pps_gpio` |
| Supplies | s2mpg11 ldo9s `vdd_gnss`, ldo10s `vdd_gnss_rf`, ldo11s `vdd_gnss_aux`; nura 0029 makes them always on, as stock does |
| Kernel nodes | `/dev/ttyBCM` (SSI packets), `/dev/bbd_control` (text commands), `/dev/bbd_patch`, `/dev/bbd_sensor`, `/dev/bbd_pwrstat` (inventory/kernel/dmesg.txt 1051-1058) |
| Driver | `bcm47765.ko` "BCM SPI/SSI Driver", GPL v2, from google-modules/gps/broadcom/bcm47765, ported in M8's gs101-mainline tree under `gps/` |
| RF | L1 + L5, 26 MHz TCXO (`FRQ_PLAN_26MHZ_2PPM_49_152MHZ_300PPB`), GPS, GLONASS, Galileo, BeiDou, QZSS, NavIC |

## (1) What the chip needs at power-up

Stock Android (inventory/init/vendor/init.gps.rc, getprop shows all four
running) runs:

| Daemon | Config | Job |
|---|---|---|
| `lhd` | `/vendor/etc/gnss/lhd.conf` | Location hub: toggles nstandby, autobauds, writes `LhePatch=/vendor/firmware/SensorHub.patch` into the chip over `/dev/ttyBCM`, then tells the driver `ESW:READY` on `/dev/bbd_control` |
| `gpsd` | `/vendor/etc/gnss/gps.xml` | Location engine: loads the second ("ESW" or "GLL") patch, which is not a file but data compiled into the 9.7 MB gpsd binary, runs the session, writes NMEA to `/data/vendor/gps/nmea_out`, does SUPL to supl.google.com and downloads Broadcom LTO orbits (`lto2.dat`) |
| `scd` | `/vendor/etc/gnss/scd.conf` (5 lines: logs, `NvStorageDir`, a TCP timeout) | Not needed; looks like a network helper for gpsd |
| `android.hardware.gnss@2.1-service-brcm` | | The Android HAL over gpsd |

So the chip needs two firmware pieces, both from the phone's own vendor
partition:

1. `SensorHub.patch`, 336,212 bytes, sha256 `ba8fe38f...d5ea55`. A text
   header (`<FormatVersion=0x00010003>`, `<BlobLength=164413>`,
   `<ChangeList=625212>`, `<PatchAddress=...>`, `<Blob=...>`) then `f1`
   memory-write records. Same hash in inventory/firmware/files.tsv and in
   the factory image.
2. The ESW patch inside `/vendor/bin/hw/gpsd`. gpsd carries one per chip
   revision (4775_B0, 4775_B1, 4775_FF, 4776_FF, 4776_A0, all changelist
   543153). nura's `bcm4776-fwcut` finds the 4776_A0 record and writes
   `gll-patch-4776_A0.bin`: two segments, 528 bytes at 0x05fdf0 and 58,616
   bytes at 0x068000, sha256 `ec0aa23a...f3f378`. Checked on 2026-11-25
   against `oriole-cp3a.261005.002.a1-factory.zip`.

gps.xml, lhd.conf and scd.conf are not needed by the open daemon. The
settings in them that matter (921600 baud on the link, L1+L5, the TCXO plan,
`PowerMode="3"`) are either done by the bbd driver or hard-coded in the
session the daemon replays.

### Is there a plain NMEA mode?

No. Nothing in the chip speaks NMEA. On stock, NMEA comes out of gpsd on the
host (`NmeaOutName="/data/vendor/gps/nmea_out"`, `LogFacMask` `LOG_NMEA`).
The chip speaks Broadcom's binary stack, which nura documented:

1. SSI frames on `/dev/ttyBCM`: `b0 00 | seq | len | flags | fields | payload | crc | b0 01`, CRC-8 poly 0x4d, reliable frames acked.
2. TLVs inside: `05` memory write, `37` call, `46` version, `1e`/`1f` the MeIf stream each way.
3. MeIf messages: `c0 c1 | id u16 | len u16 | csum u16 | data | seq u16 | c0 c4`.

The MeIf layer is the same "MEIF" Replicant met on the older BCM4751 in 2012.
What makes the 4776 easy is its on-chip "micro-nav": the chip computes the
fix itself, and one `SendBatchMeas` flush a second returns a 0x8101
COMPACTMEAS message with position, altitude, speed, track, UTC, DOPs, error
estimate and every satellite. The daemon only runs the session and formats
NMEA. No host position engine, no assistance data.

### Other open work

| Source | What it gives |
|---|---|
| pixel6-mainline-nura `main/bcm4776-gnssd` (GPL-3.0-or-later) | The working daemon, fwcut, systemd socket and service, geoclue drop-in, a Waydroid HAL. In `build/cache/kernel-gs101/nura-a74e18d....tar.gz` already |
| nura kernel patches 0028 to 0031 | Unbind teardown fix, GNSS LDOs always on, SPI chip select as a GPIO (without it MISO reads 0 and the chip never answers), 8-bit SPI words and the inverted `strcmp` in `bbd_control`. All in our kernel |
| M8's gs101-mainline `gps/` | Google's GPL bcm47765 + bbd driver ported to mainline |
| Replicant BCM4751 wiki | Older chip, same MEIF layer, never finished. Background only |
| Mainline `drivers/gnss` | No Broadcom driver. A 2022 LKML thread on BCM4751 bindings has a prototype on someone's to-do list |
| gpsd, osmocom, Ubuntu Touch, Sailfish | Nothing for BCM477x found. Halium ports reuse Android's vendor gpsd, which we do not do |

## Policy check

- No vendor binary runs. bcm4776-gnssd is open source; gpsd is only read as
  a file to cut the ESW patch out of it.
- Both firmware pieces come from the owner's own factory image or vendor
  partition at build or install time, the same as firmware-wildos-oriole.
  One point to note: the ESW patch is firmware data embedded in a vendor
  executable rather than a firmware file. We copy only the chip's bytes.
- The daemon is GPL-3.0-or-later. We would ship it unmodified or with our
  changes under the same licence, built from the pinned commit.

## (2) The route to geoclue

1. **Firmware.** `gps/firmware.sh <factory.zip> <out>` writes
   `SensorHub.patch` and `gll-patch-4776_A0.bin`. Then fold the same steps
   into `firmware/build.sh` so firmware-wildos-oriole installs them to
   `/usr/lib/firmware/brcm/bcm4776/`.
2. **Daemon.** `gps/build.sh` builds `bcm4776-gnssd` static arm64 from the
   pinned nura commit, after checking its sha512 against the APKBUILD. Once
   it works, package it as a .deb (say `wildos-gnss-oriole`) in the same
   way, with the nura units: `bcm4776-gnssd.socket` on
   `/run/gnss-share.sock`, mode 0660 group geoclue, so the chip only powers
   up while geoclue has a client and goes back to standby 10 s after.
3. **geoclue.** Drop-in `/etc/geoclue/conf.d/90-bcm4776-gnssd.conf`:
   `[network-nmea] enable=true, nmea-socket=/run/gnss-share.sock`. Our
   `90-wildos.conf` turns off wifi, 3g, cdma and static only, so it does not
   fight this. geoclue-2.0 is already in the image (image/rootfs.yaml) and
   wild-apps depends on it; the Location broker (docs/platform.md, D105) needs
   no change. gpsd (the open source one) is not needed.
4. **Device glue.** Enable the socket in the oriole device recipe. Check
   whether `bcm47765` autoloads from the `ssp-spi,bcm4775` compatible or
   needs a modules-load.d entry.
5. **Later.** Warm start: save the chip's NVRAM reports (MeIf 0x81d0) and
   send them back, which nura lists as not done; that turns 40 s cold fixes
   into seconds. Time injection is already done from the system clock.
   A-GNSS (SUPL, LTO) stays off: it tells Google or Broadcom where the phone
   is. If it is ever added, it is a setting, off by default, as
   docs/platform.md already says for the 6T.

What must be learned on the phone:

- The SPI device name and `nstandby` path (the daemon defaults to
  `/sys/bus/spi/devices/spi10.0/nstandby`).
- That `cs-gpios` is in the live device tree and the three GNSS supplies are on.
- That the chip answers sync and takes the 336 KB patch (nura: no retries
  once CS is a GPIO).
- Time to first fix by a window and outdoors, satellites seen, L5 present.
- Standby current with the LDOs always on, against the session current.
- That trixie's geoclue (2.7.x) reads `nmea-socket` and hands fixes to the
  Location broker.

## (3) The probe kit

| File | What |
|---|---|
| `build.sh` | Builds `out/`: static `bcm4776-gnssd` and `nmea-cat`, nura's fwcut, units, geoclue drop-in, `probe.sh`. Needs Docker Desktop running (`wildos-mobile-build:dev`) |
| `firmware.sh` | Factory zip to `SensorHub.patch` + `gll-patch-4776_A0.bin`. Runs in WSL or the build container (python3, debugfs). Tested 2026-11-25 |
| `nmea-cat.c` | Connects to the NMEA socket (which is what powers the chip), copies NMEA to stdout, reports time to satellites and to first fix |
| `probe.sh` | On the phone, as root. `probe.sh` alone only reads: modules, nodes, SPI binding, nstandby path, device tree CS GPIO, supplies, firmware hashes, geoclue version and config, kernel log. `probe.sh run 180` then runs one session on a private socket with a full chip trace and stops the chip after |

Results land in `/root/gps-probe-<time>/` and a tarball. The NMEA log and
`chip-trace.jsonl` hold the phone's position: pull them to the PC, never
commit them.

## On-phone steps

On the PC, in WSL from the repo:

```sh
devices/google-oriole/gps/firmware.sh oriole-cp3a.261005.002.a1-factory.zip devices/google-oriole/gps/out/fw
devices/google-oriole/gps/build.sh
```

Copy `devices/google-oriole/gps/out/` to `/root/gps/` on the phone, then:

```sh
sh /root/gps/probe.sh               # read-only checks
sh /root/gps/probe.sh run 180       # by a window or outside
```

If `nmea-cat` reports a first fix, wire it up live:

```sh
install -m 755 /root/gps/bcm4776-gnssd /usr/bin/
install -d /lib/firmware/brcm/bcm4776 && cp /root/gps/fw/* /lib/firmware/brcm/bcm4776/
cp /root/gps/bcm4776-gnssd.service /root/gps/bcm4776-gnssd.socket /etc/systemd/system/
cp /root/gps/geoclue-bcm4776-gnssd.conf /etc/geoclue/conf.d/90-bcm4776-gnssd.conf
systemctl daemon-reload && systemctl enable --now bcm4776-gnssd.socket && systemctl restart geoclue
```

Then ask for a location from Maps or Weather through the Location prompt and
watch `journalctl -fu bcm4776-gnssd`. If `probe.sh` says nstandby is not
on spi10.0, add `-n <path>` to the service's `ExecStart` before that.

If the chip does not answer: no `nstandby` means bcm47765 did not bind
(check the device tree node and the module); "no sync reply" means CS or the
supplies (0029, 0030); patch download retries mean the SPI word size (0031).
The trace and the daemon log say which.
