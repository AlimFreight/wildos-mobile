# wildos-fingerprint

Fingerprint unlock for the Pixel 6's under-display sensor (and the OnePlus
6T's, below). Google's own
fingerprint HAL, Trusty KeyMint, Trusty Gatekeeper, `storageproxyd` and
`trusty_apploader`, taken from the owner's factory image, run in a sandbox
and talk to Trusty, where the Goodix trusted app (`g6.app`) captures,
matches and keeps the templates. A bridge of ours is the HAL's only client
and serves fprintd through libfprint's `omamobile_udfps` driver
(`packages/libfprint`). Ported from Omamobile's `omamobile-fingerprint`
(MIT, https://github.com/derekross/omamobile); the phone's side, the
bring-up order and the open questions are in
`devices/google-oriole/fingerprint/`.

```
wild-shell lock screen and Settings (fprintd's D-Bus API) / sudo (PAM)
  -> fprintd -> libfprint omamobile_udfps
       | /run/wildos-fp/sock/bridge.sock (the wildos-fp user, 0600; root connects)
  -> wildos-fp-bridge (bionic) ............................ sandbox
       | AIDL over the sandbox's own binderfs
  -> Goodix HAL, KeyMint, Gatekeeper, storageproxyd, apploader (Google's)
       | /dev/trusty-ipc-dev0, /dev/goodix_fp, RPMB bsg node, dma_heap/system
  -> Trusty: g6.app, KeyMint, Gatekeeper, storage
```

## Files

| Path | What |
|---|---|
| `/usr/lib/wildos-fp/wildos-fp-chroot` | the runner: `prepare`, `start`, `check`, `ns`, `run` |
| `/usr/lib/wildos-fp/wildos-fp-bridge`, `wildos-fp-shim.so` | the bionic programs (`bionic/`) |
| `/usr/lib/wildos-fp/devices/oriole.conf` | per phone: trusted app, KeyMint, panel, LHBM switch |
| `/usr/lib/wildos-fp/props.conf`, `props-oriole.conf` | properties for the HAL |
| `/usr/sbin/wildos-fp-ctl` | talk to the bridge by hand (bring-up) |
| `wildos-fp-prepare.service`, `wildos-fp.service` | host-side checks, then the sandbox |
| `/etc/pam.d/wild-shell-fingerprint` | a PAM conversation for a finger, for anything that wants one (the shell uses fprintd's D-Bus API) |
| `/usr/lib/wildos-fp/wildos-fp-resetlockout`, `org.wildos.fingerprint.policy` | clears the sensor's lockout after a PIN unlock (checks the PIN first) |
| `50-wildos-fingerprint.rules` | the person at the phone may enroll their own fingers |
| `/etc/pam.d/sudo-wildos-fingerprint`, `/etc/sudoers.d/wildos-fingerprint` | sudo: finger, then password |
| `fprintd.service.d/wildos-fp.conf` | points the driver at the bridge |
| `/usr/lib/udev/rules.d/70-wildos-fingerprint.rules` | `/dev/wildos-fp/rpmb`, `/dev/wildos-fp/touch` |
| `/usr/lib/modprobe.d/wildos-fingerprint.conf` | `goodix_fp` never loads on its own |
| `/var/lib/wildos-fp/` (0700 root) | the owner's vendor tree (`android/`), Trusty's stores, the copies |

Google's files are never in the package. Nothing is enabled or started at
install: the first start writes Trusty's secure storage to the RPMB, which
cannot be undone (`devices/google-oriole/fingerprint/RUNBOOK.md`).

## Building

`tools/build.sh -d google-oriole packages -- wildos-fingerprint`. The build
fetches the Android NDK r27c into `build/cache` (`upstream.conf`) and builds
the shim and the bridge with its clang against its bionic stubs and
`bionic/stubs/libbinder_ndk.c`, so no Google file is needed to build. Built
instead against the extracted image (`make -C bionic NDK=... CHROOT=build/fingerprint-vendor/root`,
after `tools/extract-fingerprint-vendor`), both programs come out byte for
byte the same, which also proves every symbol they take is exported by the
phone's own `libc.so` and `libbinder_ndk.so`. `test/all` checks the runner's
guards against fake trees.

## The sandbox

The owner's condition for running Google's code is privacy, so the stack
gets nothing it does not need. Two layers: `wildos-fp.service`'s systemd
sandbox, and the runner's own namespaces and chroot inside it. The runner
itself is the only root process; it is a shell script of ours and runs no
Google code.

### What runs as whom

| Process | User | Capabilities | Stock Android ran it as |
|---|---|---|---|
| `wildos-fp-chroot` (supervisor) | root | the bounding set below | (init) |
| `servicemanager`, `vndservicemanager` | wildos-fp | none | system |
| `storageproxyd` | wildos-fp | CAP_SYS_RAWIO, CAP_SYS_CHROOT (ambient; the kernel lets SG_IO on the RPMB node through only with RAWIO) | system |
| `trusty_apploader` | wildos-fp | none | system, group shell |
| KeyMint (`keymint-service.trusty`) | wildos-fp | none | nobody, group drmrpc |
| Gatekeeper (`gatekeeper-service.trusty`) | wildos-fp | none | system |
| Goodix HAL | wildos-fp, nice -20 | none | system, groups system input, priority -20 |
| `wildos-fp-bridge` | wildos-fp | none | (FingerprintService, SystemUI) |

`wildos-fp` is a system user of its own (`sysusers.d`), never uid 1000:
that is Android's "system" and the first person's uid on Debian, and sharing
it would let the person's apps signal or trace the HAL. Every program is
started with `chroot --userspec`, so it never holds a capability, with
`NoNewPrivileges` set and no set-uid files anywhere it can reach.

### Network

None. The unit has `PrivateNetwork=yes`, `IPAddressDeny=any` and
`RestrictAddressFamilies=AF_UNIX AF_NETLINK`; the runner adds a second empty
network namespace of its own (`unshare --net`), so the stack has none even
when run by hand. The only interface in it is a loopback that is down; no
address, no route, nothing reaching the host. `AF_UNIX` is for the bridge's
socket (a file, reached by fprintd by its path), `AF_NETLINK` for the sensor's
interrupt messages (netlink protocol 25). That needs Wild OS's `goodix_fp`,
which registers its netlink socket in every network namespace; Omamobile's
driver had it in the initial namespace only, which is why Omamobile's HAL
shared the host's network.

### Filesystem

The unit: `ProtectSystem=strict`, `ProtectHome=yes` (no `/home`, `/root`,
`/run/user`), `PrivateTmp=yes`, `ProtectKernelTunables=yes`,
`ProtectKernelModules=yes`, `ProtectKernelLogs=yes`, `ProtectControlGroups=yes`,
`ProtectClock=yes`, `ProtectProc=invisible`, `PrivateIPC=yes`,
`ProtectHostname=yes`. Writable for the unit: `/var/lib/wildos-fp`,
`/run/wildos-fp`, `/run/wildos-fp-ui` and the LHBM attribute.

The runner then builds the chroot on a tmpfs at `/run/wildos-fp/root` in a
private mount namespace (and private PID, IPC and UTS namespaces), and the
Android processes see only this:

| In the chroot | From | Mount |
|---|---|---|
| `/system`, `/vendor`, `/apex` | `/var/lib/wildos-fp/android/root` (checked against its `MANIFEST` at every start) | ro, nosuid, nodev |
| `/wildos/wildos-fp-shim.so`, `/wildos/wildos-fp-bridge` | `/usr/lib/wildos-fp` | ro, nosuid, nodev |
| `/data` | `/var/lib/wildos-fp/data` (owned by wildos-fp, 0700) | **rw**, nosuid, nodev, noexec |
| `/data/vendor/ss/persist` | `/var/lib/wildos-fp/persist-ss` (Wild OS's copy of persist's `ss/`) | **rw**, nosuid, nodev, noexec |
| `/tmp` | a private 16 MB tmpfs | **rw**, nosuid, nodev, noexec |
| `/dev` | a private tmpfs with only the nodes below | ro, nosuid, noexec |
| `/dev/binderfs` | a private binderfs instance | binder, hwbinder, vndbinder: wildos-fp 0600; binder-control: root only |
| `/dev/socket/wildos-fp` | `/run/wildos-fp/sock` (the bridge's socket) | **rw**, noexec |
| `/dev/socket/wildos-fp-ui` | `/run/wildos-fp-ui` (`state.json` for the shell, `inhibit/`) | **rw**, noexec |
| `/dev/__omamobile_props__` | a private 1 MB tmpfs (the property store) | **rw**, noexec |
| `/dev/block/by-name/mfg_data` | `/run/wildos-fp/mfg_data.img`, this boot's scratch copy of the calibration | **rw** (the HAL opens it so); never the partition |
| `/sys` | a tmpfs: `devices/system/cpu` (ro bind), copies of three device tree properties (`compatible`, `model`, `chosen/plat`), the panel's name and rate | ro |
| `/sys/class/backlight/panel0-backlight/local_hbm_mode` | the panel's `/sys/bus/mipi-dsi/devices/1c2c0000.dsi.0/local_hbm` | **rw**, the only kernel attribute |
| `/proc` | a new procfs for the PID namespace, `hidepid=invisible`; `cmdline` and `bootconfig` masked with an empty file (they carry the serial) | nosuid, nodev, noexec |

Nothing else: no `/home`, no `/etc` of the host's (`/etc` is the image's
`/system/etc`), no host `/dev`, `/sys` or `/run`, no device tree (it holds
the serial number), no `/dev/kmsg`, no `/dev/trusty-log0`. Google's
partitions are not in the chroot at all: `persist`, `mfg_data` and `efs` are
read only by `wildos-fp-prepare` on the host, from Wild OS's read-only mount
of persist and from `mfg_data`'s block device, which udev keeps `ro=1`.

### Devices

Only these, each a node of its own the runner makes in the private `/dev`
(owned by wildos-fp; the touchscreen read-only), and enforced a second time
by the unit's cgroup device filter (`DevicePolicy=closed`), which applies
whatever path a node is reached by:

| Node in the chroot | Host device | Unit's DeviceAllow |
|---|---|---|
| `/dev/trusty-ipc-dev0` | Trusty IPC | `/dev/trusty-ipc-dev0 rwm` |
| `/dev/goodix_fp` | the sensor's reset and interrupt control | `/dev/goodix_fp rwm` |
| `/dev/sg-rpmb` | the UFS RPMB well-known LUN's bsg node, `/dev/bsg/0:0:0:49476` (`/dev/wildos-fp/rpmb`) | `/dev/wildos-fp/rpmb rwm` |
| `/dev/binder`, `/dev/hwbinder`, `/dev/vndbinder` | the private binderfs instance | `char-binder rw` |
| `/dev/dma_heap/system` | the system DMA heap (`trusty_apploader` hands `g6.app` over in a dma-buf) | `/dev/dma_heap/system rwm` |
| `/dev/input/touchscreen` (0400) | the panel's touchscreen (`/dev/wildos-fp/touch`), read by the bridge | `/dev/wildos-fp/touch rm` |
| `null`, `zero`, `full`, `random`, `urandom` | | systemd's implicit list |

The LHBM switch is an attribute, not a device: the bridge may write it
because prepare gives its group (wildos-fp) write access (`0664`), and it is
the only writable path under `/sys`.

The RPMB node is the only raw storage path in. There is no SCSI generic
driver in our kernel, and `storageproxyd` speaks SG_IO version 3, which the
bsg node refuses; the shim rewrites that one ioctl as version 4 for a
character device that is not sg, with the same command, buffers, sense data
and status. Nothing else reaches a LUN.

### System calls and the rest

`SystemCallArchitectures=native`, `SystemCallFilter=~@clock @cpu-emulation
@debug @module @obsolete @raw-io @reboot @swap` (no ptrace, no
`perf_event_open`, no module loading, no raw port I/O), `LockPersonality=yes`,
`RestrictSUIDSGID=yes`, `RestrictNamespaces=mnt pid net ipc uts`,
`UMask=0077`. The runner's bounding set: `CAP_SYS_ADMIN` (mounts,
namespaces), `CAP_SYS_CHROOT`, `CAP_SETUID`, `CAP_SETGID`, `CAP_MKNOD`,
`CAP_CHOWN`, `CAP_FOWNER`, `CAP_DAC_OVERRIDE`, `CAP_DAC_READ_SEARCH`,
`CAP_KILL` and `CAP_SYS_NICE` (the HAL's priority). Left out on purpose:
`MemoryDenyWriteExecute` and `RestrictRealtime` (untested against bionic's
linker and the HAL's threads; the runbook's last step tries them).

### Checking it on the phone

With the stack running (`systemctl is-active wildos-fp`):

```sh
P=$(cat /run/wildos-fp/ns.pid)               # the sandbox's PID 1, as the host sees it

# Network: only a loopback, down; no addresses, no routes.
nsenter -t "$P" -n ip -d link                # expect: 1: lo: <LOOPBACK> ... state DOWN
nsenter -t "$P" -n ip addr; nsenter -t "$P" -n ip route   # expect: nothing but lo, no route
[ "$(readlink /proc/$P/ns/net)" != "$(readlink /proc/1/ns/net)" ] && echo "own netns"

# Users and capabilities: every Google process and the bridge as wildos-fp,
# no capabilities, no new privileges, seccomp on.
for p in $(pgrep -f '/vendor/bin|/system/bin/servicemanager|wildos-fp-bridge'); do
  printf '%s ' "$(ps -o user=,args= -p "$p" | cut -c1-70)"
  grep -E '^(CapEff|CapPrm|NoNewPrivs|Seccomp):' /proc/$p/status | tr -s '\t\n' '  '; echo
done                                          # expect: wildos-fp, CapEff 0, CapPrm 0, NoNewPrivs 1, Seccomp 2

# Devices: only the nodes in the table.
nsenter -t "$P" -m find /run/wildos-fp/root/dev -type c -o -type b
systemctl show wildos-fp -p DevicePolicy -p DeviceAllow

# Mounts: rw only where the table says.
nsenter -t "$P" -m findmnt -R -o TARGET,FSTYPE,OPTIONS /run/wildos-fp/root | grep -w rw

# No home: the unit's namespace cannot even list it.
nsenter -t "$P" -m ls /home                  # expect: Permission denied (ProtectHome)

# The unit's own view of its exposure.
systemd-analyze security wildos-fp.service
```

Every file, socket and device each Google process touches, over an
enrollment and an unlock (`strace` from a development image; the sandbox
denies ptrace from inside, not from the host's root):

```sh
pids=$(pgrep -d, -f '/vendor/bin|/system/bin/servicemanager|wildos-fp-bridge')
strace -f -tt -e trace=%file,%network,ioctl -o /root/fp.strace -p "$pids" &
# enroll a finger in Settings, lock, unlock with it, then:
kill %1
grep -E 'socket\((AF_INET|AF_INET6|AF_PACKET)' /root/fp.strace       # expect nothing
grep -E 'connect\(' /root/fp.strace | grep -v AF_UNIX                  # expect nothing
grep -oE '"/[^"]*"' /root/fp.strace | sort | uniq -c | sort -rn | less  # every path: /data, /dev nodes above, the image
grep -E '"/(home|root|run/user|etc/shadow)' /root/fp.strace           # expect nothing
```

And that Google's partitions are as they were:

```sh
sha256sum /run/oriole/persist/ss/0 /var/lib/wildos-fp/persist-ss/0   # both equal the provenance line
grep persist-ss/0 /var/lib/wildos-fp/provenance
cat /sys/class/block/$(basename "$(readlink -f /dev/disk/by-partlabel/persist)")/ro   # 1
```

## The OnePlus 6T

The 6T's sensor is Goodix optical too, but its trusted app runs in
Qualcomm's QSEE, not Trusty, and OnePlus's HAL is a legacy libhardware
module. So the 6T has a runner of its own, `wildos-fp-fajita`, with the same
sandbox and the same socket, and nothing above the socket changes: fprintd,
libfprint's `omamobile_udfps`, the lock screen, Settings, sudo and the
lockout reset are shared. The bring-up is in `devices/oneplus-fajita/fingerprint/`.

```
fprintd -> libfprint omamobile_udfps
     | /run/wildos-fp/sock/bridge.sock
  -> fajita-fp-bridge (bionic, API 30), wildos-fp ............ sandbox
       OnePlus's goodix.fod.sdm845.so loaded in it, Qualcomm's keymaster
       (shared HMAC) and gatekeeper (the enroll token) called from it
       | /dev/qseecom, /dev/ion (wildos_qsee), /dev/goodix_fp
  -> QSEE: gfp9508, keymaster
       | listener requests through wildos_qsee
  -> qseecomd, root with $QSEECOMD_CAPS only: the RPMB (an sg node), ssd,
     persist's data/ (read-write in the sandbox only)
```

| Path | What |
|---|---|
| `/usr/lib/wildos-fp/wildos-fp-fajita` | the runner: `check`, `paths`, `prepare`, `start`, `stop`, `ns` |
| `/usr/lib/wildos-fp/wildos-fp-fajita-setup` | first start: builds `/var/lib/wildos-fp/android` from the phone's partitions |
| `/usr/lib/wildos-fp/wildos-fp-exec` | starts qseecomd as root in the chroot with only the listed capabilities |
| `/usr/lib/wildos-fp/fajita-fp-bridge`, `fajita-fp-shim.so` | the bionic programs, built for API 30 |
| `/usr/lib/wildos-fp/devices/fajita.conf`, `props-fajita.conf` | sensor circle, panel, attributes, qseecomd's capabilities, properties |
| `wildos-fp-fajita-setup.service` | once, while `/var/lib/wildos-fp/android` is missing |
| `wildos-fp-fajita-prepare.service`, `wildos-fp-fajita.service` | host side, then the sandbox; enabled by the 6T's image |
| `/usr/lib/wildos-android11-runtime` | Android 11's bionic, system libraries and ICU (`wildos-android11-runtime`, AOSP) |

### First start

`wildos-fp-fajita-setup` mounts the active slot's `vendor` (else the other
slot's) and `modem` read-only in its own mount namespace, and builds the
tree `tools/extract-fingerprint-vendor -d fajita` makes on a PC: the HAL
modules, `libQSEEComAPI`, `qseecomd` and its listeners, Qualcomm's
gatekeeper and keymaster and their `DT_NEEDED` closure (read with a small
ELF reader, the phone has no readelf), the runtime package's files, and
the trusted apps (`cmnlib`, `cmnlib64`, `gfp9508`, `sl7000`) from the modem
partition under `vendor/firmware_mnt/image`. Then `MANIFEST`, `SOURCE` and
`DEVICE`, and checks that every interpreter and symlink resolves. A library
neither the vendor partition nor the runtime has stops it with its name.
Delete `/var/lib/wildos-fp/android` (or run it with `--force`) to have it
built again.

### Every start

`prepare` loads `wildos_qsee` and `goodix_oneplus_fp`, puts `cmnlib` and
`cmnlib64` where the kernel's firmware loader finds them (the loader's
extra search path, `/var/lib/wildos-fp/firmware` unless one is set), gives
the `wildos-fp` group the panel's `hbm` and the sensor's `touch` and
`ui_ready`, checks the tree against its `MANIFEST`, and refuses one boot
after a start that never reached the bridge: a TrustZone fault resets the
phone, and this keeps a bad start from doing it at every boot.

`start` builds the chroot as the Pixel's does (tmpfs root, the tree
read-only, `/data` from `/var/lib/wildos-fp/data`, a private `/dev`, a fake
`/sys`, `/proc` with `cmdline` masked), mounts `persist` read-write in its
own namespace, starts qseecomd, sets `vendor.sys.listeners.registered` once
its listeners are up, then the bridge, and clears the marker once the
bridge listens.

### The sandbox's differences from the Pixel's

| | |
|---|---|
| `/dev` | `qseecom`, `ion`, `goodix_fp` (wildos-fp), the touchscreen (0400); for qseecomd only (root): every `sgN` name as the RPMB LUN's sg node (`SG_MODE=rpmb`; `all` gives the host's nodes as the bring-up did), `bsg/ufs-bsg0`, `block/ssd`, the `bootdevice` link librpmb reads |
| `/sys` | stand-ins for OnePlus's panel and touch files (the HAL's own writes land there, the tmpfs stays writable), `soc0` copies, `sensor_version` 4 (Goodix); the real `touch`, `ui_ready` and `hbm` bound in |
| persist | read-write, nosuid, nodev, noexec, in the runner's namespace only: qseecomd's data/ is the trusted apps' secure file store |
| qseecomd | root, as stock ran it, through `wildos-fp-exec`: chroot first, then the bounding set cut to `QSEECOMD_CAPS` (no `CAP_SYS_CHROOT`, `CAP_SETUID`, `CAP_MKNOD` or `CAP_SYS_ADMIN`) |
| Unit | `DeviceAllow` for the nodes above plus the `ssd` and `persist` partitions, `CAP_SETPCAP` and `CAP_IPC_LOCK` in the runner's bounding set, no binder |

The approval of 2026-12-05 covers the routine writes qseecomd makes (RPMB,
`ssd`, persist's `data/`). RPMB key provisioning never: `wildos_qsee`
refuses the service commands that do it.
