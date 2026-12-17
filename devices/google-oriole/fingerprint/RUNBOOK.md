# Pixel 6 fingerprint: on-phone runbook

From Omamobile's F-steps (`device/cheetah/FINGERPRINT-PLAN.md` sections 6 and
F19, `device/tegu/FINGERPRINT-PLAN.md` section 7), in the order to run them on
Wild OS, with systemd and our paths. Run them in order and stop at the first
surprise; each step says what to expect, when to stop and how to roll back.
Commands are for a root shell on the phone unless they say "laptop".
Collect logs into a private directory off the repo and quote only the lines
that matter: never commit or paste vendor files, persist or mfg_data
contents, enrolled ids or serial numbers.

Hard rules for every step:

- **R7 is irreversible** (the first RPMB write). It needs the owner's go,
  recorded with the date at the end of this file, before it runs.
- **One storage proxy per boot.** Never stop and start `wildos-fp` (or any
  `storageproxyd`) in one boot: reboot. The units refuse it anyway.
- `persist`, `mfg_data` and `efs` are only ever read. Never remount persist
  read-write, never `blockdev --setrw` them.
- Announce anything visible first: from R5 on, a very bright circle lights
  over the sensor.
- Nothing may take a CPU offline at runtime while Trusty is bound.

## R0: backups and facts (read-only; risk none)

```sh
for p in persist mfg_data efs efs_backup modem_userdata; do
  d=$(readlink -f /dev/disk/by-partlabel/$p); n=$(basename "$d")
  printf '%-15s %s ro=%s %s\n' "$p" "$n" "$(cat /sys/class/block/$n/ro)" "$(sha256sum "$d" | cut -c1-16)"
done
findmnt -no SOURCE,OPTIONS /run/oriole/persist
ls -la /run/oriole/persist/ss
```

Expect every partition `ro=1`, hashes equal to the off-repo backups of
2026-11-23, persist mounted `ro,...,noload`, and
`ss/` holding `0` and `nsp`. **Stop** if any `ro=0`, persist is mounted
read-write, a hash differs from the backup with no stock boot since, or
there is no backup: take a fresh read-only backup first. Rollback: none.

## R1: Google's files and the packages (no Trusty writes; risk none)

Laptop, from the repo (WSL or the build container):

```sh
tools/extract-fingerprint-vendor ~/path/oriole-cp3a.261005.002.a1-factory.zip   # build/fingerprint-vendor
tools/build.sh -d google-oriole packages -- libfprint wildos-fingerprint
```

Expect "145 files, 28M" and the source line
`google/oriole/oriole:17/CP3A.261005.002.A1/...`. The factory image must be
the one the phone's vendor partition came from (the bootloader and Trusty
on the phone run with it). Copy `build/fingerprint-vendor/{root,MANIFEST,SOURCE,DEVICE}`
to the phone the way the bridge deploys files, then on the phone:

```sh
install -d -m 0700 /var/lib/wildos-fp /var/lib/wildos-fp/android
tar -C /var/lib/wildos-fp/android -xf /path/fingerprint-vendor.tar      # root/, MANIFEST, SOURCE, DEVICE
chown -R root:root /var/lib/wildos-fp/android; chmod -R go-w /var/lib/wildos-fp/android
(cd /var/lib/wildos-fp/android/root && awk '{print $1 "  " $3}' ../MANIFEST | sha256sum -c --quiet) && echo MANIFEST ok
apt install ./libfprint-2-2_1.94.9-1+wildos1_arm64.deb ./wildos-fingerprint_0.1.0_arm64.deb
dpkg -s libfprint-2-2 | grep Version; systemctl is-enabled wildos-fp wildos-fp-prepare
id wildos-fp; ls -l /dev/wildos-fp/
```

Expect `MANIFEST ok`, libfprint `1:1.94.9-1+wildos1`, both units
`disabled`, a `wildos-fp` system user, and the two links `rpmb` and `touch`
in `/dev/wildos-fp`. **Stop** if the MANIFEST check fails (copy again), or
fprintd pulled Debian's libfprint over ours. Rollback: `apt remove
wildos-fingerprint`; `rm -rf /var/lib/wildos-fp/android` (nothing else
exists yet).

## R2: kernel facts (read-only; risk none)

```sh
uname -r
ls -l /dev/trusty-ipc-dev0 /dev/dma_heap/system 2>&1; dmesg | grep -iE 'trusty' | head
grep -w binder /proc/filesystems
ls -l /dev/bsg/0:0:0:49476 /dev/wildos-fp/rpmb; ls /sys/class/scsi_generic 2>&1 | head -2
readlink -f /dev/wildos-fp/touch; cat /sys/class/input/$(basename "$(readlink -f /dev/wildos-fp/touch)")/device/name
L=/sys/bus/mipi-dsi/devices/1c2c0000.dsi.0/local_hbm; ls -l $L; cat $L
cat /sys/module/trusty_core/parameters/allow_cpu_offline 2>&1
grep -c trusty_transfer_mapped_memory /proc/kallsyms
zcat /proc/config.gz 2>/dev/null | grep -E 'CONFIG_DMABUF_DEBUG|CONFIG_DMA_API_DEBUG'
```

Expect the Trusty IPC node and Trusty's version and API lines in dmesg,
`nodev binder`, the bsg node behind `/dev/wildos-fp/rpmb` and no SCSI
generic nodes, the touchscreen link on the fts panel (not a virtual uinput
device), `local_hbm` reading 0, `allow_cpu_offline` N if the port has it.
Memref: either the kallsyms count is non-zero (the fix is in) or
`CONFIG_DMABUF_DEBUG` is not set. **Stop** before R7 if neither holds (the
app loader would oops the kernel, README.md "The memref fix"), if the touch
link points at a virtual device, or if `local_hbm` is missing. Rollback:
none.

## R3: Trusty ports (read-only; risk low)

```sh
/usr/lib/wildos-fp/wildos-tipc-probe apploader keymint gatekeeper goodix
```

Expect `com.android.trusty.apploader: open`, `.keymaster: open`,
`.gatekeeper: open`. `com.goodix.fingerprint.test` answers only once
g6.app is loaded; it answered on this phone before, and if it does at R7
the runner skips the app loader (a second load fails with "port already
registered"). Either answer is fine here. Never probe the
storage port (the tool refuses). **Stop** on a refused port among the first
three or a probe that hangs. Rollback: none.

R3c, only if the Trusty port has the hotplug guard (one change, reversible):

```sh
echo 0 > /sys/devices/system/cpu/cpu7/online; echo rc=$?; cat /sys/devices/system/cpu/online; dmesg | tail -2
```

Expect "Device or resource busy" and CPUs 0-7 online. If CPU 7 went
offline: `echo 1 > /sys/devices/system/cpu/cpu7/online` and **stop**.

## R4: the sensor, and its netlink in a private namespace (risk low)

```sh
modprobe goodix_fp; ls -l /dev/goodix_fp; dmesg | grep -i goodix | tail -3
grep -i goodix /proc/interrupts
python3 -c 'import time; f = open("/dev/goodix_fp", "rb"); time.sleep(2)'
grep -i goodix /proc/interrupts
unshare --net python3 -c 'import socket; s = socket.socket(socket.AF_NETLINK, socket.SOCK_RAW, 25); s.bind((0, 0)); print("netlink 25 in a new netns: ok")'
```

Expect the driver's probe line, the interrupt count rising after the open
(each open resets the sensor), and "netlink 25 in a new netns: ok". **Stop**
on regulator or PMIC errors; **stop** if the netlink line fails with
"Protocol not supported": the driver's per-namespace socket is not in, and
the sandboxed HAL would never hear the sensor. Rollback: `modprobe -r
goodix_fp` (powers the sensor down).

## R5: LHBM by hand (announce: a very bright circle; risk medium)

Screen on and unlocked:

```sh
L=/sys/bus/mipi-dsi/devices/1c2c0000.dsi.0/local_hbm
echo 1 > $L; sleep 1; cat $L; sleep 4; cat $L; echo 0 > $L; dmesg | tail -3
```

Expect a bright circle centred about (540, 1769), then off; whether it
turns itself off within about 3 s (note it: README.md asks the panel driver
to). **Stop** if the circle is elsewhere or the wrong size, flickers on, or
the panel misbehaves after off. Rollback: `echo 0 > $L`, blank and unblank
with the power key, reboot.

## R6: preconditions (read-only; risk none)

```sh
/usr/lib/wildos-fp/wildos-fp-chroot check
/usr/lib/wildos-fp/wildos-fp-chroot paths
```

Expect `preconditions met (device oriole, RPMB /dev/bsg/0:0:0:49476, touch
/dev/input/eventN)`. **Stop** on any "no ..." line: fix that one thing.
Rollback: none.

## R7: secure storage, the TA, the HALs and the bridge in one session (IRREVERSIBLE)

The owner's go and the date go at the end of this file first. Trusty clears
TD (new, empty) and writes a new TD superblock to the RPMB, as every Android
factory reset does; TP, TDP, persist and mfg_data are untouched. One start
of the service runs everything from here to R11 in one storage session; do
not use partial starts (Omamobile's stage-by-stage runs crashed Trusty's
storage app).

```sh
# --- the irreversible step ---
systemctl start wildos-fp.service
journalctl -b -u wildos-fp-prepare --no-pager
sleep 20; journalctl -b -u wildos-fp --no-pager | tail -60
grep -iE 'fs (tp|td|tdp|nsp)|super|corrupt|probe|rpmb' /dev/trusty-log0 | tail -20
```

Expect, from `wildos-fp-prepare`: "copied persist's ss/", "copied mfg_data",
"recorded in /var/lib/wildos-fp/provenance: persist-ss/0 ...", "prepared".
From `wildos-fp`: "starting servicemanager", "starting vndservicemanager",
"starting storageproxyd", `[storageproxyd]` lines handling RPMB requests,
"secure storage ready", "loading g6.app", "g6.app loaded" within seconds,
"starting keymint", "starting gatekeeper", `[fingerprint]` "HAL/TA version
is match" and "Initialization successful" with the sensor near (540, 1769),
`[bridge]` "auth-token key agreed", "gatekeeper: enrolled" and "ready on
/dev/socket/wildos-fp/bridge.sock", then "running". Trusty's log: `tp`
loaded, **`tdp` loaded**, `nsp` loaded, `td` "clear requested, create
empty"; no MAC or RPMB errors.

**Stop at once** (reboot; never restart the service) on: "Backing file probe
failed", "corrupted", "bad block count", `tdp` not loaded, an RPMB
authentication error (MAC mismatch, result codes), `[storageproxyd]` SG_IO
errors (`EINVAL`: the shim's bsg rewrite; `EPERM`: the kernel's command
filter, README.md open questions), a kernel oops in the Trusty memref path,
or a 60 s "did not report fs_ready". A TDP inconsistent with the RPMB is the
one case where going on could break stock's persistent state: take the logs
to the maintainer. **Stop** (reboot first) if a service waits on a lookup or
crashes: change one thing per boot (a property in
`/var/lib/wildos-fp/props.conf`, a prefix in the shim's absent services),
then reboot and `systemctl start wildos-fp` again; prepare refuses within
the same boot by design. Rollback: none for the RPMB; reboot drops the
proxy.

## R8: the sandbox, checked (read-only; risk none)

Run the checks in `packages/wildos-fingerprint/README.md` ("Checking it on
the phone"): the network namespace with only a down loopback, every Google
process and the bridge as `wildos-fp` with `CapEff` 0, `NoNewPrivs` 1 and
`Seccomp` 2, only the listed nodes in the chroot's `/dev`, rw mounts only
where the table says, `ls /home` denied, and `systemd-analyze security
wildos-fp.service`. **Stop** on anything outside the tables: that is a bug
in the runner or the unit. Rollback: none.

## R9: enroll through the bridge (announce: the circle; writes a template)

```sh
wildos-fp-ctl status
wildos-fp-ctl --timeout 120 enroll       # touch the circle again and again, moving the finger a little
wildos-fp-ctl list
grep -iE 'write initial superblock|assert|unclean exit' /dev/trusty-log0 | tail
```

Expect `READY 540 1769 r`, then per touch FINGER DOWN, ACQUIRED, PROGRESS id
N counting down, FINGER UP, ending ENROLLED id; Trusty's log "write initial
superblock before block N" and "version N -> N+1" (TD's first commit
flushing the clear). Captures that come back TOO_DARK (ACQUIRED 9): tune one
thing per boot in `/var/lib/wildos-fp/device.conf` (`LHBM_FIRST=1`, or
`WILDOS_FP_LHBM_SETTLE_MS=200`; the runner reads it after the shipped
device file), reboot.
ACQUIRED 11 is "immobile": move the finger between touches. **Stop** on
"auth token" refusals, ERROR 1, LOCKOUT, or "Assert fail" / "Unclean exit
from critical app" (Trusty halts, and with it the AoC: reboot, then enroll
again; Trusty clears an unusable TD by itself at mount). Rollback:
`wildos-fp-ctl delete <id>`.

## R10: verify through the bridge (risk low)

```sh
wildos-fp-ctl auth        # the enrolled finger: MATCH id
wildos-fp-ctl auth        # another finger: NOMATCH
wildos-fp-ctl delete <id> # the test print; fprintd enrolls its own next
```

**Stop** on a MATCH for the wrong finger (anti-spoofing or the wrong
props: `ro.revision`), or LOCKOUT after a few tries.

## R11: fprintd (risk low)

```sh
systemctl show fprintd -p Environment          # FP_OMAMOBILE_UDFPS=/run/wildos-fp/sock/bridge.sock
U=$(loginctl list-users --no-legend | awk '$2 != "root" {print $2; exit}')
fprintd-list "$U"
fprintd-enroll -f right-index-finger "$U"      # 20 stages
fprintd-verify "$U"                            # verify-match
```

Expect the device "Under-display fingerprint sensor" and verify-match.
**Stop** if fprintd sees no device (the drop-in; `dpkg -s libfprint-2-2`
must say `+wildos1`). Rollback: `fprintd-delete "$U"`.

## R12: PAM, lock screen and sudo (risk low)

```sh
apt install pamtester   # development image only
su - "$U" -c 'pamtester wild-shell-fingerprint '"$U"' authenticate'   # touch: "successfully authenticated"
sudo -k; su - "$U" -c 'sudo true'                                     # dev image: finger first, then the password
```

The lock screen itself needs the shell's part (README.md "What the shell
needs"); until then the PIN is the only way in, and these two checks prove
the PAM side. Rollback: `rm /etc/sudoers.d/wildos-fingerprint` gives sudo
its own service back.

## R13: on at boot, and the after-checks (risk low)

```sh
systemctl enable wildos-fp.service
systemctl start wildos-fp.service; echo rc=$?      # this boot: refused, "already ran this boot"
reboot
# after the reboot
systemctl is-active wildos-fp; journalctl -b -u wildos-fp-prepare --no-pager | tail -3
fprintd-verify "$U"
sha256sum /run/oriole/persist/ss/0 /var/lib/wildos-fp/persist-ss/0 | cut -c1-16; grep persist-ss/0 /var/lib/wildos-fp/provenance | cut -c1-16
```

Expect the refusal in the same boot, the service active by itself after the
reboot with prepare's "prepared" (no copies this time), a match, and all
three TDP hashes equal. Repeat R0's hash list: unchanged. After a day of use,
sleep cycles and three reboots, the same. **Stop** if TDP changed (record
it: going back to stock may then find TDP inconsistent). Rollback:
`systemctl disable wildos-fp`.

## R14: the last two sandbox options (risk low, one per boot)

```sh
mkdir -p /etc/systemd/system/wildos-fp.service.d
printf '[Service]\nMemoryDenyWriteExecute=yes\n' > /etc/systemd/system/wildos-fp.service.d/mdwe.conf
reboot    # then R11's fprintd-verify; then the same with RestrictRealtime=yes
```

Expect fingerprint to work unchanged; then those options move into the unit.
**Stop** on a HAL or linker crash: remove the drop-in, reboot.

## Record

| Step | Date | Kernel | Result |
|---|---|---|---|
| R0-R6 | 2026-11-24 | 7.2.0-rc3 #1 Tue Nov 24 11:02:53 | pass; persist has no ss/nsp (Trusty starts an empty one); no CPU hotplug guard in our Trusty port, nothing takes CPUs offline; memref fix not in, DMABUF_DEBUG off |
| R7 go (owner) | 2026-11-24 | | Option A approved: stores as Wild OS files, Google partitions read only; backups verified the same day |
| R7-R10 | 2026-11-24 | 7.2.0-rc3 #1 Tue Nov 24 12:44:03 | pass after fixes (0.1.2 to 0.1.7: shim reachable, RPMB capability, property and LHBM paths, TDP check follows the live store); sandbox checked (own netns with only lo, uid wildos-fp, no capabilities but storageproxyd's two); enrolled and matched from the shell and Settings |
| R13 | 2026-11-24 | same | wildos-fp.service enabled at boot |
