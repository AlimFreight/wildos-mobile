# Pixel 6 fingerprint

The under-display sensor is a Goodix optical one whose capture, matching and
template storage all run in a signed trusted app in Trusty (`g6.app`). No
open driver can read it. What works, as Omamobile proved on the Pixel 7 Pro
and the Pixel 9a, is Google's own stack, unchanged, from the owner's own
factory image: the Goodix fingerprint HAL, Trusty KeyMint and Gatekeeper,
`storageproxyd` and `trusty_apploader`, in a small bionic chroot, with a
bridge of ours in front that fprintd reaches through libfprint. Wild OS runs
it in a strict sandbox, because privacy is the owner's condition for running
Google's code at all.

| Piece | Where |
|---|---|
| The runner, bridge, shim, units, PAM, udev, the sandbox | `packages/wildos-fingerprint` (its README lists exactly what the sandbox allows and how to check it) |
| libfprint with the `omamobile_udfps` driver | `packages/libfprint` (Debian's 1.94.9 plus one patch) |
| Google's files, from the owner's factory image | `tools/extract-fingerprint-vendor` into `build/fingerprint-vendor` (gitignored), then the phone's `/var/lib/wildos-fp/android` |
| The on-phone steps, in order | [RUNBOOK.md](RUNBOOK.md) |
| Upstream | https://github.com/derekross/omamobile: `device/cheetah/FINGERPRINT-PLAN.md`, `FINGERPRINT-RESEARCH.md`, `device/tegu/FINGERPRINT-PLAN.md` |

## How the Pixel 6 differs from Omamobile's phones

| | Pixel 7 Pro (Omamobile) | Pixel 6 (Wild OS) |
|---|---|---|
| Trusted app | `g7.app` | `g6.app` (port `com.goodix.fingerprint.test`, same) |
| KeyMint HAL | C++ `keymint-service.trusty` | the same (port `com.android.trusty.keymaster`) |
| RPMB | `/dev/sg1`, SCSI generic | no `sg` in our kernel: the SCSI device's bsg node `/dev/bsg/0:0:0:49476`, with the shim turning `storageproxyd`'s SG_IO v3 into v4 |
| TDP (Trusty's persistent store) | `persist:/ss`, read with `debugfs` | `persist:/ss` too, copied from Wild OS's read-only mount at `/run/oriole/persist` (`ro,noload`, block device `ro=1`) |
| Panel LHBM | backlight attribute `local_hbm_mode` + `allow_lhbm` | our s6e3fc3 driver's `/sys/bus/mipi-dsi/devices/1c2c0000.dsi.0/local_hbm` (0/1), set per device in `devices/oriole.conf` |
| Panel, sensor | 1440x3120, sensor (717, 2360) r 121 | 1080x2400 (s6e3fc3), sensor about (540, 1769) |
| Network | shares the host's (their `goodix_fp` netlink is initial-namespace only) | none: Wild OS's `goodix_fp` registers netlink 25 per namespace |
| Users | everything root | everything `wildos-fp`, no capabilities |
| Vendor tree | `/usr/lib/omamobile-fp/root` | `/var/lib/wildos-fp/android` (`/usr` is the signed read-only system) |

Stock oriole runs `storageproxyd -d /dev/trusty-ipc-dev0 -r /dev/sg1 -p
/data/vendor/ss -t ufs` (`init.gs101.rc`), links `/mnt/vendor/persist/ss` to
`/data/vendor/ss/persist`, and loads `g6.app` at `post-fs-data`
(`init.raviole.rc`). The runner does the same inside the chroot, with
`-r /dev/sg-rpmb` (the bsg node), `/data` = `/var/lib/wildos-fp/data` and
`/data/vendor/ss/persist` = `/var/lib/wildos-fp/persist-ss`.

## Trusty's stores: the owner's option A

Decided by the owner: Trusty's stores live only as Wild OS-owned files under
`/var/lib/wildos-fp` (0700 root; the files themselves owned by the sandbox
user). Google's `persist`, `mfg_data` and `efs` are only ever read, never
written. The Pixel 6 has no `trusty_userdata` or `trusty_persist`
partitions, so there is nothing to map: TD is files in
`/var/lib/wildos-fp/data/vendor/ss` (Trusty clears an empty TD and starts
it fresh, as at a factory reset), TDP and `nsp` are a copy of persist's
`ss/`, made once by `wildos-fp-prepare`, which is the starting point Trusty
then uses. TP lives in the RPMB itself.

The TDP guard (from Omamobile's F19): `wildos-fp-prepare` refuses to start
storage once the TDP copy, or persist's own `ss/0`, no longer matches the
hash it recorded when it made the copy. Once Linux had written TDP, every
further start would move Trusty's RPMB anchor on from what stock Android on
slot A would read; refusing keeps the phone as it was found and costs only
fingerprint (the PIN unlocks). Omamobile's Pixel 7 Pro has run with an
unchanged TDP copy since 2026-11-02. Stock on slot A needs a factory reset
in any case (its TD went with its userdata), and fingerprints and
Gatekeeper's state never cross between the two systems.

The RPMB write at the first start cannot be undone. One storage proxy per
boot: Trusty keeps every store's state until a reboot, and a storage proxy
stopped and started again in one boot crashed Trusty's storage app on the
Pixel 7 Pro. The units have no `Restart=`, `wildos-fp-prepare` refuses a
second run in the same boot, and `wildos-fp-chroot start` needs the one-time
token prepare leaves.

## What the kernel needs (the other session's work)

- Trusty (`trusty_core`, `trusty_ipc`, `trusty_virtio`), `/dev/trusty-ipc-dev0`,
  and the CPU hotplug rule: nothing may take a CPU offline while Trusty is
  bound (a trusted app pinned to that CPU would never run, and the HAL would
  block forever). Omamobile's port refuses it with
  `trusty_core.allow_cpu_offline=0`.
- `goodix_fp` (`/dev/goodix_fp`, its device tree node and supply) with the
  netlink socket (protocol 25) registered per network namespace. The
  sandbox gives the HAL an empty network namespace, so with Omamobile's
  initial-namespace-only socket the HAL would never hear the sensor's
  interrupt.
- binderfs with `binder,hwbinder,vndbinder` (built in: done), `system_heap`
  (`CONFIG_DMABUF_HEAPS_SYSTEM=m`: there), the bsg node for the RPMB LUN
  (`CONFIG_BLK_DEV_BSG=y`: there; no `CONFIG_CHR_DEV_SG` needed).
- The panel's `local_hbm` attribute. Omamobile's panel drivers refuse LHBM
  on a dark or blanked panel or at brightness 0, turn it off on blank, and
  switch it off by themselves after at most 3 s; the bridge refreshes it
  every 2 s while a finger stays down. Ours should do the same, so a bridge
  that dies with the circle lit cannot leave it on.
- The memref fix, or `CONFIG_DMABUF_DEBUG` off (below).

## The memref fix

Omamobile's first run of the app loader on the Pixel 7 Pro (F5, 2026-10-13)
oopsed as soon as `trusty_apploader` sent `g7.app`: a translation fault in
`dcache_clean_poc_nosync`, called from `dma_direct_map_sg` <-
`trusty_transfer_memory` <- `tipc_ioctl`. The loader hands the app to Trusty
in a dma-buf from `/dev/dma_heap/system` (ordinary pages). Google's Trusty
driver maps that dma-buf twice: once properly, through its attachment
(`dma_buf_map_attachment`), and then again with `dma_map_sg()` on the table
it got back. The second mapping reads the table's struct pages, which an
importer must not use. With `CONFIG_DMABUF_DEBUG=y` (the default under
`DEBUG_KERNEL` in their config) the dma-buf core hands importers a copy of
the table that carries only DMA addresses, with NULL pages; a NULL page
became a physical address far outside RAM and the cache clean faulted.
Google's own kernel builds without that check, which is why stock works.

The fix, Omamobile kernel commit `b9af5fe2d` "trusty: share a dma-buf by its
attachment's DMA addresses": the memref path shares the attachment's DMA
addresses as they are (dma-direct with no offset, so they are the physical
addresses FF-A wants) and no longer maps a second time. It adds
`trusty_transfer_mapped_memory()` and `trusty_reclaim_mapped_memory()` for an
already mapped table; every other caller of `trusty_transfer_memory()` is
unchanged. That is the symbol their runbook greps `/proc/kallsyms` for.

Our kernel lacks it. Our gs101 config (pixel6-mainline-nura's) has
`CONFIG_DEBUG_KERNEL=y` but `# CONFIG_DMABUF_DEBUG is not set`, so the
trigger of that oops is absent and the unfixed driver may well load `g6.app`
as stock does. The double mapping is still wrong (an importer touching
pages, and twice the cache maintenance), and the moment `DMABUF_DEBUG` or
`DMA_API_DEBUG` is turned on, or the Trusty device sits behind an IOMMU,
the loader step breaks. Recommendation: port the fix with the Trusty
driver; until then keep `CONFIG_DMABUF_DEBUG` off. The runbook checks one
or the other before the app loader runs (R2).

## What the shell needs

wild-shell (0.3.18) and wild-settings (0.6.3) do all of this, through
fprintd's D-Bus API (wild-shell `src/fingerprint.cpp`, wild-settings
`src/fingerprint.cpp`); `tests/emu/fingerprint.py` drives both in the
emulator against a stand-in for fprintd and the bridge. The package still
ships `/etc/pam.d/wild-shell-fingerprint`
(`pam_fprintd.so max-tries=1 timeout=30`) for anything that wants PAM. What
the shell does, and why:

1. **When to offer it**: the lock is up, the panel is lit (LHBM, and so a
   capture, works only on a lit panel: wake, then touch), fprintd lists an
   enrolled finger for the person (`net.reactivated.Fprint.Device.
   ListEnrolledFingers`), and the PIN has been entered once since boot. The
   login keyring opens with the PIN only (`Keyring::open(pin)`), so the
   first unlock after a boot stays PIN-only, as on Android.
2. **The conversation**: either fprintd's D-Bus API directly
   (`Manager.GetDefaultDevice`, `Device.Claim("")`, `VerifyStart("any")`,
   the `VerifyStatus` signal: `verify-match` unlocks, `verify-no-match`
   counts a failure and starts again, `VerifyStop` and `Release` when the
   PIN unlocks or the screen goes dark), which is what we recommend: it can
   be cancelled at once and reports each touch. Or PAM, as `Auth` does for
   the PIN, with `wild-shell-fingerprint`, one touch per `pam_authenticate`,
   restarted after `PAM_AUTH_ERR`, stopped on `PAM_AUTHINFO_UNAVAIL` (no
   bridge). pam_fprintd cannot be cancelled from another thread, so a PAM
   conversation has to run in a child process the shell kills when the PIN
   wins or the screen turns off; fprintd then drops the claim. polkit's
   default for `net.reactivated.fprint.device.verify` already allows the
   active session.
3. **The target**: `/run/wildos-fp-ui/state.json` (world-readable, written by
   the bridge): `{"op":"idle|enroll|auth","finger":false,"x":540,"y":1769,
   "r":...,"w":1080,"h":2400,"seq":N,"acquired":N,"remaining":N,"error":N,
   "last":"none|enrolled|match|nomatch|lockout|error","contact":false}`.
   x, y and r are panel pixels; draw a faint target there while `op` is
   `auth` or `enroll`, hide it while `finger` is true (the LHBM circle takes
   over). `/run/wildos-fp-ui/off-reason` says `data-check` when the TDP
   guard refused: show fingerprint as unavailable, not broken.
4. **The PIN pad clear of the sensor**: the circle is around y 1769 of 2400.
   No key may sit over it: a finger on the sensor must not type a digit.
5. **The keyboard over the sensor**: while the on-screen keyboard covers the
   sensor, keep a file `/run/wildos-fp-ui/inhibit/osk-$USER` fresh (touch it
   every 5 s, remove it when the keyboard hides). The bridge ignores touches
   that start on the sensor while a regular file there is under 15 s old,
   so key taps neither light the circle nor count as failed attempts.
6. **The unlocking touch**: after a match the finger is often still down
   when the lock goes; keep home's long press and gestures off until
   `contact` is false, plus 500 ms (at most 10 s).
7. **Lockout**: the TA's `LOCKOUT` reaches fprintd as a general device
   error ("Too many attempts, try again later"; fprintd's
   `verify-unknown-error`), and `last` is `lockout` in `state.json`: PIN only
   for a while, and stop restarting the conversation. A permanent
   lockout needs `RESETLOCKOUT` from the bridge, which fprintd has no API
   for: after a PIN unlock the shell runs `wildos-fp-resetlockout` through
   pkexec (`org.wildos.fingerprint.reset-lockout`) with the PIN on its
   standard input. The helper checks the PIN with PAM itself before it
   sends `RESETLOCKOUT` (`wildos-fp-ctl`), as polkit lets any program in
   the session start it.
8. **Settings**: Welcome's `fingerprint` step and the Fingerprint page
   enroll through fprintd (`EnrollStart("right-index-finger")`,
   `EnrollStatus` with 20 stages, `enroll-completed`). The progress shown
   is `remaining` in `state.json`, as the 20 stages run out long before the
   sensor's 40 or so touches. polkit's default for
   `net.reactivated.fprint.device.enroll` asks for the person's password
   through an agent, which Wild OS does not have;
   `50-wildos-fingerprint.rules` lets the person at the phone enroll, and
   Settings asks for the PIN itself first. Offered once fprintd lists a
   device and `state.json` exists (the bridge ran this boot).

sudo on development images: `/etc/sudoers.d/wildos-fingerprint` points sudo
at `/etc/pam.d/sudo-wildos-fingerprint` (finger first, ten seconds, then
sudo's own stack).

## Open questions

- **Touchscreen**: the udev link takes the one non-virtual touchscreen
  (`ID_INPUT_TOUCHSCREEN`, the fts panel). The bridge scales its axes to
  panel pixels by the evdev maxima. The runbook checks both.
- **LHBM**: whether s6e3fc3 takes LHBM at 60 Hz or wants its peak rate (90
  Hz), the settle time before `onUiReady` (bridge default 120 ms,
  `WILDOS_FP_LHBM_SETTLE_MS`), and circle first or pointer first
  (`LHBM_FIRST`). Tuned in R9 through `/var/lib/wildos-fp/device.conf`.
- **What the HAL reads that the sandbox hides**: the device tree beyond
  `compatible`, `model` and `chosen/plat`, `/dev/trusty-log0` (the 9a's HAL
  opens it), thermal zones, `/sys/module/trusty_*/parameters/use_high_wq`
  (stock lets it write those). Each shows as a failed open in the HAL's log
  or in strace; add one at a time, only what it needs.
- **Unprivileged RPMB access**: stock runs `storageproxyd` as `system`
  without capabilities, so the kernel's SCSI command filter allows its
  SECURITY PROTOCOL IN/OUT on an fd opened for writing; the bsg path uses
  the same filter. If R7 shows `EPERM` on SG_IO, give `storageproxyd` alone
  `CAP_SYS_RAWIO` (ambient) rather than root.
- **The calling uid**: binder now reports the `wildos-fp` uid, not
  Android's 1000. Nothing in Omamobile's runs needed 1000; if a HAL refuses
  a caller, the shim can answer `getuid()` with 1000 for it.
- **persist's ss/**: expected to hold `0` (TDP) and `nsp`; prepare copies
  every regular file there and refuses without `0`.
- **The sandbox's last two options**: `MemoryDenyWriteExecute=yes` and
  `RestrictRealtime=yes` are off until tried against bionic's linker and the
  HAL's threads (R14).
