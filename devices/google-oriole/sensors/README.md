# Pixel 6 sensors: rotation, light, proximity

Issue 5 in docs/phone-issues.md: the screen does not rotate. Research done
2026-11-25 with the phone disconnected; nothing here has run on the phone
yet.

## Short answer

The accelerometer can only be reached through the AoC. The protocol it
speaks (Google's USF) has already been reverse engineered and runs on this
same kernel: pixel6-mainline-nura's `main/oriole-sensors`, at the very
commit our kernel is pinned to (kernel/gs101/kernel.conf, PATCHES_COMMIT).
That package replaces iio-sensor-proxy with a small daemon that owns
`net.hadess.SensorProxy` on the system bus and gets its readings from the
AoC. wild-shell's rotation code (packages/wild-shell/src/rotation.cpp)
already talks to `net.hadess.SensorProxy`, so it needs no change. The
quickest route is to prove it on the phone with `usf-probe` (this
directory) and then ship that daemon. Light and proximity come along too.

## 1. Is the IMU on a bus the CPU can reach?

No. Evidence:

- Stock device tree (inventory/kernel/fdt.dtb, decompiled): no
  accelerometer, gyro, light or proximity node on any CPU-side bus. The
  enabled I2C buses carry the laser AF (stmvl53l1), NFC (st21nfc), haptics
  and wireless charging (cs40l25a, p9412, m24c08), and USB/charging (max77759
  family). The enabled SPI buses carry GNSS (bcm4775), the eSEs (st33, st54),
  modem boot, touch (st,fts) and the speaker amps (cs35l41). The `sensor@N`
  nodes are cameras (lwis).
- The AoC node (`/aoc@19000000`) holds the sensor rails itself:
  `sensor_1v8-supply` and `sensor_3v3-supply`, `sensor_power_list =
  "sensor_1v8" "sensor_3v3"` (S2MPG11 LDO7S `vdd_sensors` and LDO6S
  `vdd_prox` in our mainline tree). Its GPIO and USI blocks sit inside the
  AoC's own address space (`gpio-base = <0xb70000>` within `blk_aoc`), and
  Linux never sees them.
- Stock kernel config (inventory/kernel/config.txt): only the IIO core,
  there for ADCs. No LSM6DSx, TMD37xx or other sensor driver, and none of
  the 316 vendor modules (modinfo.txt) is one.
- Stock Android reads sensors through `sensors.usf.so` and `libusf.so`
  (hal/vendor-binaries.txt), under `android.hardware.sensors-service.multihal`.
  init.usf.rc keeps the sensor registry in `/mnt/vendor/persist/sensors/registry`.
- The parts, per nura's reverse engineering: LSM6DSR (accel and gyro),
  TMD3719 (light and proximity), MMC56x3x (magnetometer), ICP10101
  (barometer), VD6282 (spectral light sensor). All of them sit on the
  AoC's own I2C or SPI buses.

So there is no IIO route short of replacing the AoC firmware.

## 2. What the USF channels carry, and what is documented

Kernel side, open (GPL-2.0), and already in our build: Google's `aoc`
out-of-tree driver as ported in M8's gs101-mainline (`aoc/` in that tree,
built by kernel/gs101/build.sh as `aoc_core`, `aoc_char_dev`,
`aoc_channel_dev`, `aoc_control_dev`).

- `aoc_channel_dev` binds the services `com.google.usf`,
  `com.google.usf.non_wake_up`, `com.google.chre[.non_wake_up]`,
  `com.google.bt[.non_wake_up]` and `usf_sh_mem_doorbell`, and makes
  `/dev/acd-<service>` (mode 0666).
- Each open() is its own channel: the driver picks a channel number and
  sends the AoC `{0, AOCC_CMD_OPEN_CHANNEL, n}`. write() prepends the
  channel number. read() returns one message with the number removed. The
  limit is 1024 bytes per message including the 4-byte channel number.
  Several clients can share the service at once.
- The driver sends SUSPEND_PREPARE and WAKEUP_COMPLETE to `com.google.usf`
  around system sleep, and holds a 200 ms wakelock for wake-up messages.
- Trap: `aoc_char_dev` makes its nodes with the same `acd-<service>` names
  and takes any service no named driver has claimed yet. If it loads before
  `aoc_channel_dev`, `/dev/acd-com.google.usf` exists but is a raw node with
  no channel framing. nura's fix is a softdep
  (`softdep aoc_char_dev pre: aoc_alsa_dev aoc_control_dev aoc_channel_dev`).
  `usf-probe check` shows which class owns the node.

Message format (USF), from nura's `oriole-sensors/README.md` and
`oriole_usf.py`, worked out with Ghidra on `libusf.so` and `sensors.usf.so`.
Google publishes no documentation for it.

- Every message is one FlatBuffer: `UsfMsg {0 type: u32, 1 payload: [u8]}`.
  Type 1 is a request, 2 a response, 3 a fragment, 5 an event, 9 a sample
  event.
- Request `{0 req_type, 1 req_id, 2 server, 3 payload: [u8]}`, response
  `{0 req_type, 1 req_id, 2 status, 3 payload}`. Messages over about 1000
  bytes go as fragments `{0 1, 1 total_len, 2 offset, 3 chunk}` of the whole
  serialized message. Batched samples come back fragmented too.
- Servers are found by UUID (GET_SERVER, req 3, on server 1): the sensor
  manager is `6b31cbf0744a14a1d4e8ae8a3e09fc4d` and the registry
  `d76a14cc264deea1c6406f8b461682c0`. Each sensor is a server too.
- No sensor exists until the AP loads the registry: REGISTRY_LOAD_SCRIPT
  (req 0x18) with the `.reg` script text, the device CDT and the MLB. The
  CDT is `product<<16 | stage<<12 | major<<8 | minor<<4 | variant` from
  `/chosen/plat`, which is 0x36100 on this phone (product 3, stage 6, major
  1 in the stock tree). The MLB is -1 here (pcbcfg does not start with
  "MLB"). The order is `oriole_dvt.reg`, `append/motion_state.reg`, then
  this phone's `*_fac_cal.reg` from persist, then `+/ loaded=1`. About a
  second later SENSOR_LIST (req 5) returns about 41 sensors.
- SENSOR_INFO (req 4) returns `{0 name, 1 type, 2 max range f32, 3 min
  period ns, 6 max period ns, 9 resolution, 10 registry path}`.
  START_SAMPLING (req 8) takes `{0 mode (1 continuous, 2 on change), 1
  period ns, 2 max latency ns}` and returns `{0 handle}`. STOP (req 9)
  takes `{0 handle}`.
- A sample event's payload is `u32 1, u32 0, u32 handle, u16 type, u8
  count, u8 value bytes`, then for each sample a `u64` AoC timestamp and the
  `f32` values. The accelerometer gives m/s^2 in Android's frame (x right,
  y up, z out of the screen), already factory calibrated.

Other prior work checked: Google's CHRE host protocol is open source, but it
would need a nanoapp built and signed for the AoC, so it is a dead end.
`waydroid-sensors-usf` (also in nura) is a second USF client written in C,
an Android sensors HAL for Waydroid, which is useful as a C reference for
the same protocol. No Ubuntu Touch, Droidian or FuriLabs work exists for
gs101 sensors that does not go through Android's HAL (libhybris), which is
not our route.

## What Wild OS already has

- Kernel: the AoC modules, plus nura's patches 0026 (doorbell list bug in
  aoc_channel_dev) and 0027 (sensor rails fetched lazily; without it the
  hub probes its sensors unpowered), because build.sh applies all of nura's
  patches.
- Firmware: oriole-firmware copies `aoc.bin` and both vendor registry
  scripts from the phone's own vendor partition at its first start, the
  scripts to `/var/lib/wildos/firmware/oriole-sensors/` (nura's
  `firmware-google-oriole/sensors` list).
- Persist, the factory calibration: `run-oriole-persist.mount`, read-only
  at `/run/oriole/persist` with the block device set to ro=1.
- `/chosen/plat` and `/chosen/config`: our U-Boot copies the stock
  bootloader's `/chosen` (devices/google-oriole/u-boot/wildify.py), so the
  CDT can be read on the phone.
- python3, python3-gi and iio-sensor-proxy are in the image
  (image/rootfs.yaml).
- wild-shell rotation: it claims the accelerometer and follows
  `AccelerometerOrientation` on `net.hadess.SensorProxy`. Settings has the
  Auto-rotate switch.

Not checked yet, and only the phone can answer: whether the AoC firmware is
online under Wild OS today (it boots through GSA; the fingerprint RUNBOOK
notes it stops when Trusty halts, which suggests it runs), and which AoC
modules load and in what order.

## 3. The plan

Route A, userspace, the recommended one: a `net.hadess.SensorProxy` service
over USF.

iio-sensor-proxy cannot be fed from userspace, because it only reads IIO
devices and there is no uinput for IIO. The D-Bus API is the right place to
plug in. nura's `oriole-sensorproxy` does exactly that: it claims a sensor
only while a client holds a claim, and pauses while the panel is off. It is
what nura ships for this kernel pin.

1. Prove it with `usf-probe` (steps below). About 15 minutes.
2. Package it as `wildos-oriole-sensors` (device package or overlay):
   - `oriole_usf.py`, `oriole-usf-setup`, `oriole-sensorproxy` and the
     units from nura, with Wild OS paths: the registry is in
     `/var/lib/wildos/firmware/oriole-sensors`, and the DPMS file is
     found by glob (`/sys/class/drm/card*-DSI-1/dpms`) rather than
     hard-coded to `card1`.
   - `/usr/lib/modprobe.d/oriole-aoc.conf` with nura's softdep, and
     `aoc_channel_dev` loaded through modules-load.d rather than by the
     setup script.
   - A drop-in that keeps iio-sensor-proxy from starting
     (`ConditionPathExists=!` on our proxy), the D-Bus policy, and the units
     enabled. List the new overlay files in fix-overlay-modes.sh.
   - Licence: nura's sensor files are GPL-3.0-or-later, while the files we
     have taken from them before were MIT. Shipping them as separate
     programs in the image is fine, but they keep their licence and their
     headers. The alternative is a C or Qt rewrite against the protocol
     notes above, which is a day or so of work and would also take Python off
     the boot path. Ship nura's first, rewrite later
     if boot time calls for it.
3. Check rotation in wild-shell: the four orientations, the Auto-rotate
   switch, and lock-screen behaviour.
4. Then the extras the same daemon gives: `ProximityNear` (turning the
   screen off during calls, once calls exist), `LightLevel` (auto-brightness;
   nura's `oriole-autobrightness` is a starting point, but our shell should
   own brightness), and the compass.

Route B, a kernel IIO driver over AoC: an in-kernel USF client
(FlatBuffers in C, fragmentation, the registry load from firmware files)
registering IIO accel, light and proximity devices, so the stock
iio-sensor-proxy works untouched. It is cleaner for upstream-style
packaging and for other stacks, but it means weeks of work and a kernel
build per iteration, and the registry and calibration loading would still
need userspace or request_firmware. Not worth doing before Route A ships.
Revisit only if we want the sensors without a daemon, for example for
power reasons.

Confidence: high that Route A works. The protocol, the kernel patches and
the firmware are the ones nura runs, on the same kernel commit and the same
vendor build (firmware 20260405 = CP1A.260405.005, which nura tested). The
risks: the AoC not being online under Wild OS, module order (aoc_char
taking the USF service), and persist calibration file names differing on
this phone. Each is caught by `usf-probe check`.

## usf-probe

Our own client for the protocol, written from the notes above. It is one
Python file with no dependencies beyond python3. Commands:

| Command | Does | Sends to the AoC |
|---|---|---|
| `check` | modules, AoC state and services, which driver owns the node, rails, CDT, registry files, iio-sensor-proxy | nothing |
| `services` | the AoC's own service list | nothing |
| `list` | sensors with type, range and periods | queries only |
| `load-registry [-n]` | what the stock HAL does at boot; `-n` only shows the plan | the registry scripts (gone at the next AoC restart) |
| `stream NAME [-s S] [-p MS] [--on-change]` | samples one sensor | start and stop |
| `rotate [-s S]` | accelerometer to `normal`, `left-up`, `right-up`, `bottom-up` | start and stop |
| `raw [-s S]` | hex dump of everything arriving | nothing |

`-t` before any command prints every message in hex, both ways. Persist is
only ever read.

## On-phone steps

From the PC, with the phone on the bridge (login.ps1 uses the development
PIN for sudo):

```powershell
cd wildos-mobile\devices\google-oriole
.\bringup\push.ps1 -Path sensors\usf-probe -Dest /tmp/usf-probe -Mode 755
.\bringup\login.ps1 -Commands 'sudo /tmp/usf-probe check', 'sudo /tmp/usf-probe services', 'lsmod | grep aoc', 'sudo dmesg | grep -iE "aoc|usf" | tail -40'
```

If `aoc_channel_dev` is not loaded and aoc_char owns the node:

```sh
sudo modprobe -r aoc_char_dev; sudo modprobe aoc_channel_dev; sudo modprobe aoc_char_dev
```

If a rail is off: `echo 1 | sudo tee /sys/devices/platform/soc@0/19000000.aoc/sensor_power_enable`.
Run `check` again until it shows no FAIL lines. Then:

```sh
sudo /tmp/usf-probe load-registry -n     # plan: which scripts, CDT 0x36100
sudo /tmp/usf-probe load-registry        # every status 0, then "41 sensors" or near it
sudo /tmp/usf-probe list                 # look for "LSM6DSR Accelerometer", "TMD3719 Proximity", "TMD3719 Ambient Light"
sudo /tmp/usf-probe rotate -s 30         # turn the phone through all four edges
sudo /tmp/usf-probe stream "TMD3719 Proximity" --on-change -s 15   # cover the top of the screen
sudo /tmp/usf-probe stream "TMD3719 Ambient Light" -p 200 -s 10
```

What to learn, and what to write down here afterwards:

- Whether the AoC is online, and its firmware revision.
- The module order needed (whether the softdep is required).
- The registry statuses and sensor count, and the persist calibration file
  names that actually exist (they go in the package's load list).
- The orientation strings for each physical edge, which must match the
  transforms in wild-shell's rotation.cpp: upright gives `normal`, and
  right edge up gives `right-up`.
- The proximity "near" threshold (nura uses distance < 4.9).
- Whether the probe exits cleanly and a second run sees the registry
  already loaded. If it does, the setup is idempotent and a restarted
  daemon is safe.

If any request times out, rerun it with `-t` and save the hex. A
`usf-probe raw -s 10` in a second shell while the first one works shows
whatever else the hub sends.
