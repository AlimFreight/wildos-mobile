# Kernel hardening: the planned layer

Wild OS ships without kernel hardening for now (D46: make it work first,
harden later). This page lists what the hardening layer will add, so it can
be built and measured as one change when its time comes. It will be a third
config fragment, `kernel/wildos-hardening.config`, applied after
`kernel/wildos-base.config` and the device fragment, plus a short list of
command line parameters. Nothing below is in the kernel or the image today.

The list comes from the system audit (docs/system-audit.md, Kernel section)
and from what Android GKI and the Kernel Self Protection Project enable by
default. Each item is cheap unless the note says otherwise.

## Security modules

- Yama (`SECURITY_YAMA`), so `kernel.yama.ptrace_scope` can stop one app
  from reading another's memory. Mobian's sdm845 config has no Yama.
- Lockdown in integrity mode (`SECURITY_LOCKDOWN_LSM`,
  `SECURITY_LOCKDOWN_LSM_EARLY`, `LOCK_DOWN_KERNEL_FORCE_INTEGRITY`): root
  cannot change the running kernel (no unsigned modules, no /dev/mem writes,
  no kexec). Needs module signing first.
- An explicit LSM order: landlock, lockdown, yama, apparmor, bpf.
- `SECURITY_DMESG_RESTRICT`.

## Module signing

- `MODULE_SIG`, `MODULE_SIG_FORCE`, `MODULE_SIG_ALL`, SHA-512.
- Key handling: the kernel build generates a fresh key pair in
  `certs/signing_key.pem` when none is given. The private key signs that
  build's modules and is deleted with the build tree; it is never committed
  and never leaves the build container. Only the public certificate is built
  into the kernel. The cost is that no module built later (DKMS) can load,
  which is what we want on a phone. If reproducible builds need a stable
  key, it comes from a CI secret mounted at build time, not from the repo.

## Memory safety

- `HARDENED_USERCOPY`, `FORTIFY_SOURCE`, `INIT_ON_ALLOC_DEFAULT_ON`
  (`INIT_STACK_ALL_ZERO` and `STACKPROTECTOR_STRONG` are on in Mobian's
  config already).
- `ZERO_CALL_USED_REGS`, `RANDOM_KMALLOC_CACHES`, `SHUFFLE_PAGE_ALLOCATOR`,
  `SLAB_MERGE_DEFAULT` off, `RANDOMIZE_KSTACK_OFFSET_DEFAULT`.
- `BUG_ON_DATA_CORRUPTION`, `LIST_HARDENED`, `KFENCE` (sample interval
  100 ms).
- Not planned: `INIT_ON_FREE_DEFAULT_ON` (zeroes all RAM at boot and every
  freed page; 4.7 s of boot in the VM), `slab_debug` (turns off the slab fast
  path and printk pointer hashing). Measure on the 6T before revisiting.

## Interfaces to remove

- `LEGACY_TIOCSTI`, `LEGACY_PTYS`, `DEVPORT`, `KEXEC_FILE`, `CRASH_DUMP`,
  `PROC_MEM_FORCE_PTRACE`, `IO_STRICT_DEVMEM`, `USERFAULTFD`.
- `DEBUG_FS` (with `ZSMALLOC_STAT`, which selects it). Before this goes,
  the EAS check on the 6T must move from debugfs to sysfs and dmesg.
- `ANDROID_BINDER_IPC`: nothing uses it (no Android compatibility layer, D71).

## Later, with a Clang build

- `CFI_CLANG` and `SHADOW_CALL_STACK`, as Android ships. Mobian builds with
  GCC, so this means owning a Clang toolchain and its breakage.

## How to land it

Add the fragment to `FRAGMENTS` in `kernel/<family>/kernel.conf`, run
`tools/kernel.sh config` (it fails on any option that does not apply), build,
and compare boot time, frame times and battery drain against the same build
without it.
