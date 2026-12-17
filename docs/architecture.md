# Architecture

How the pieces fit. The spec ([spec.md](spec.md)) says what we build; this
file says how the repo turns it into images.

## Layers

| Layer | Source | Where it lives here |
|-------|--------|---------------------|
| Kernel | Debian `linux-image-arm64` on QEMU; on phones our builds of mainline kernels (sdm845 for the OnePlus 6T, gs101 for the Pixel 6) | `kernel/`, `devices/<device>/` |
| Base system | Debian Trixie + Mobian archive | `image/rootfs.yaml` |
| Hardening | Kicksecure packages + our defaults | `packages/wildos-mobile-base/` (M2) |
| Boot and unlock | Plymouth theme + initramfs unlock | `packages/wildos-mobile-branding/` (M3) |
| Display server | wild-compositor, our fork of Phoc with the shell's window controls | `packages/wild-compositor/` |
| Shell | wild-shell, Qt 6 / QML on wild-compositor | `packages/wild-shell/` |
| Apps | Wild OS platform apps from the Store, run sandboxed by the wild-apps runtime (bubblewrap + portals); no Flatpak | `apps/`, `packages/wild-store/`, `packages/wild-apps/` |

## Image build

`tools/build.sh image` runs two debos recipes inside the build container:

1. `image/rootfs.yaml` makes an architecture-wide root filesystem: debootstrap
   Trixie, add the Mobian archive, install the Mobian base and Phosh
   metapackages, create the user. The result is cached as
   `build/rootfs-arm64-phosh.tar.gz` and reused until `--rebuild-rootfs`.
2. `image/image.yaml` unpacks that rootfs, partitions and encrypts a disk
   image, installs our packages from `build/debs`, and hands over to the
   device's own recipes (`devices/<device>/device.yaml` for the kernel,
   `finish.yaml` for whatever boots it).

debos runs inside fakemachine, a small KVM guest, so the build never needs
root on the host. fakemachine only sees the recipe's own directory, so
`build.sh` stages `image/` and `devices/<device>/` into one tree before each
run.

Every device directory has a `device.conf` (architecture, image size,
development PIN, disk key cost, unlock keyscript), a `device.yaml` (kernel
and device packages) and a `finish.yaml` (boot files).

## Boot and unlock

One logo, one PIN, one loading animation, and no text or black frame
between them. Each stage hands the display to the next on the same
picture (D107):

1. The bootloader. On the Pixel 6, Google's bootloader shows its own splash,
   then our U-Boot (`devices/google-oriole/u-boot`) clears it and draws the
   Wild OS logo, silently and without a menu; the menu only comes up when
   the Wild OS entry fails. QEMU loads the kernel directly.
2. The kernel's command line keeps the panel free of text: `quiet splash
   loglevel=3 vt.global_cursor_default=0`, and `fbcon=vc:2-6`,
   so no console the boot writes to is ever drawn.
3. Plymouth (`wildos-mobile-branding`) shows the same logo, where U-Boot
   drew it.
4. cryptsetup asks for the disk PIN through `wild-unlock`: it opens on that
   logo and fades in the lock screen's PIN pad. On the PIN it fades back to
   the logo, lets go of the display without closing it, and has Plymouth
   take over on that frame (`plymouth update --status=wild-unlock`, then
   `reactivate`).
5. Plymouth's loading phase: the colour dims under the outline, the trace
   runs round the W and the bar closes in on 78 percent.
6. Before the session, Plymouth is only deactivated (wild-shell's drop-ins
   for `plymouth-quit` and `plymouth-quit-wait`), so its frame stays up.
   wild-compositor's first commit carries the frame Plymouth settles on
   (`/usr/share/wildos/boot/handover-WIDTH.png`) and holds it until the
   shell's start-up window maps.
7. The shell's `BootFinish.qml` starts from that frame, takes the bar from
   78 percent to full, completes the outline and zooms through the W into
   home. The disk PIN counts as the lock screen's (docs/updates.md, "One
   PIN"), so there is no second one. `wild-boot-handover.service` then
   quits Plymouth.

Image layout: a plain ext4 `/boot` (kernel and initramfs) and a LUKS2 root.

## QEMU virtual phone

`qemu-virt` is an aarch64 `virt` machine. QEMU loads the kernel, initramfs
and command line exported next to the image, so there are no firmware or
bootloader screens. It has a portrait 720 x 1440 virtio GPU, virtio tablet
and keyboard, an empty USB controller and user-mode networking. On an x86 PC
it runs under TCG emulation, so it is slower than a real phone; that is fine
for shell and app work.
