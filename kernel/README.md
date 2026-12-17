# Kernels

Every device runs a kernel from the device's maintainers (Mobian for the
phones we start with). Wild OS changes only the configuration, never the
source, so each upstream bump is a rebuild and not a rebase.

## How a device gets its kernel

A device's `devices/<device>/kernel.conf` names its kernel and firmware
packages. There are two routes:

- **A kernel we build** (OnePlus 6 and 6T today): a family directory here,
  `kernel/<family>/`, pins Mobian's source package and lists our config
  fragments. `tools/kernel.sh -f <family> build` produces the kernel and
  firmware packages in `build/kernel/<family>/debs`. The kernel package
  Provides Mobian's package name, so Mobian's support metapackages install on
  top of it unchanged.
- **Mobian's kernel as it is**, for any other Mobian device: the device's
  `kernel.conf` names Mobian's packages (for example `sdm845-support`, or the
  device's `*-support` metapackage) and nothing here is built. Such a device
  gets Wild OS's userspace policy (crash logs, panic behaviour) from
  `wildos-mobile-kernel`, which works with any kernel, but not the config
  fragments until it gets a family directory.

The VM images use Debian's generic kernels and are not built here.

## Fragments

Applied in order on top of the vendor defconfig:

1. `wildos-base.config`: policy for every phone. Crash logs (pstore and
   ramoops built in), panic reboots after 10 s, no hypervisor, no 32-bit
   compat, no NUMA, full preemption with a runtime switch, HZ 250, schedutil
   and EAS, uclamp, PSI, cgroup freezer, MGLRU, zram with zstd, huge pages
   on request. Names no SoC or driver.
2. `<family>/wildos-<family>.config`: what that SoC's vendor config builds
   that no phone uses (server networking, RAID, other boards' drivers).
   Drivers a phone or a USB OTG peripheral can use stay.
3. Later, `wildos-hardening.config` (see `docs/kernel-hardening.md`).

Each fragment lists only options that differ from the vendor config or that
Wild OS depends on. `tools/kernel.sh` checks every line against the final
`.config` and fails if any did not apply (renamed, lost a dependency, or
forced back on by a `select`), so a Mobian bump cannot drop a setting
silently.

## Commands

```
tools/kernel.sh config          # configure and check, about a minute
tools/kernel.sh build           # kernel and firmware packages, 8 minutes on 16 cores
tools/kernel.sh check-update    # exit 3 when Mobian has a newer upload
tools/kernel.sh bump            # move the pin to it, then build
```

Sources are checked end to end: Mobian's `InRelease` against
`mobian-archive-keyring` (from Debian), `Sources.gz` against `InRelease`, the
`.dsc` against the pin (or, when bumping, against the signed index), and the
tarballs against the `.dsc`. Firmware files are pinned by SHA-256 in
`<family>/firmware.list`.

## Boot image on the 6T

The 6T boots an Android boot image from `boot_a` or `boot_b`: the gzipped
kernel with the device tree appended, plus the initramfs. Both slots are
64 MiB (`BOARD_BOOTIMAGE_PARTITION_SIZE := 67108864` in LineageOS's
`android_device_oneplus_sdm845-common`, `BoardConfigCommon.mk`); confirm on a
phone with `fastboot getvar partition-size:boot_a` (expect `0x4000000`).
Mobian's `qcom-phone-utils` rebuilds the image on every kernel or initramfs
update (`/etc/kernel/postinst.d/zz-qcom-bootimg`).
