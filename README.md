# Wild OS Mobile

A private, touch-first Linux phone system from the makers of
[Wild OS](https://wildos.io). Debian underneath, mainline Linux kernels, a
hardened base, our own shell and apps, and signed A/B updates that go back by
themselves if a new version doesn't start. No accounts, no telemetry, nothing
phones home.

**It's an alpha.** It runs well enough to try, and it will have rough edges.

## Phones

| Phone | Install | Known issues |
|-------|---------|--------------|
| OnePlus 6T (`oneplus-fajita`) | [Web installer](https://wildos.io/install/) | Finds the mobile network but doesn't hold it yet: use Wi-Fi. A fix will come as an update. |
| Pixel 6 (`google-oriole`) | [Web installer](https://wildos.io/install/) | Calls and texts are untested. On IPv6-only networks (such as EE) apps that need IPv4 don't work over mobile data. |

The installer runs in Chrome, Edge or Brave on a computer, takes about 15
minutes and wipes the phone. It tells which phone is connected. The OnePlus 6,
Pixel 6 Pro and Pixel 6a look alike but can't run this release.

Releases are on the [Releases](https://github.com/wildorigins/wildos-mobile/releases)
page and at `https://dl.wildos.io/mobile/<phone>/`. Each one is signed, and
an installed phone updates itself from there.

## Building

A Linux machine, or Windows 11 with WSL2, with:

- bash and git
- Podman or Docker (the build script picks Podman if both are present)
- `/dev/kvm` for image builds (WSL2 on Windows 11 has it by default)
- about 25 GB free disk and 8 GB RAM

Everything else (debos, QEMU, the aarch64 firmware, linters, Debian packaging
tools) lives in the build container, so nothing is installed on the host.

On Windows, run every command below from a WSL2 shell inside this directory,
not from PowerShell or Git Bash.

## Build and run

```sh
tools/build.sh container     # build the build container (once, or after it changes)
tools/build.sh packages      # build our Debian packages into build/debs
tools/build.sh image         # build build/wildos-mobile-qemu-virt.img
tools/build.sh run           # boot it in a QEMU window
tools/build.sh test-boot     # boot headless and check it reaches the lock screen
```

The first `image` build takes about 20 minutes (it downloads and installs
around 1,000 packages for arm64 under emulation); the root filesystem is then
cached in `build/`, so later image builds take a couple of minutes. In QEMU the
lock screen is up about 40 seconds after power-on.

`tools/build.sh --help` lists every command and option.

Development images use PIN `123456` for the disk and for the lock screen
(user `wild`). They are for QEMU only.

What you see when it boots: black, the Wild OS start-up animation, the disk
unlock screen, the animation again while the phone starts, then the Wild OS
lock screen. In QEMU the unlock screen answers itself with the development PIN
after six seconds, because touch and keys do not reach it inside the VM yet
On the lock screen, swipe up (drag with the
mouse) and type the PIN.

`tools/build.sh packages` must run before `image`; the packages land in
`build/debs` and the image installs them. `tools/ui_tour.py` (run inside the
container) drives the shell and saves a screenshot of every screen.

## The emulator

`tools/emu.sh` runs the real x86 image (`qemu-x86`) under KVM, in a phone
shaped window, and can be driven from scripts at the same time. It is the
way to try the shell; `tools/dev-shell.sh` only shows how it looks.

```sh
tools/build.sh -d qemu-x86 packages image   # once, and after shell changes
tools/emu.sh start                          # window; add --headless for none
tools/emu.sh wait                           # until it is logged in (~20 s)
tools/emu.sh test                           # interaction tests (tests/emu)
tools/emu.sh stop
```

With the mouse: swipe up on the lock screen and type `123456`. Click or
swipe up on the home bar for home, hold it for recent apps, pull down from
the top left for notifications and the top right for quick controls.

Scripts use `tools/emu.sh tap X Y`, `swipe X1 Y1 X2 Y2`, `type TEXT`,
`shot FILE.png`, `sh 'CMD'` (root in the guest) and `user 'CMD'` (the session
user). `tools/emu.sh qml` runs the guest's shell on the repo's QML without
an image build, for trying a QML change in about 40 seconds.
`tools/emu.sh deploy wild-settings wild-shell` builds those packages and
installs them into the running guest; rebuild the image only when the base
system (image/, devices/) changes. Changes made
inside the guest last until `stop`; `reboot` keeps them.

The phone's system is read-only and updates as a whole, signed image into
the other of two slots, going back by itself if the new one does not start
properly ([docs/updates.md](docs/updates.md), releasing:
[docs/releasing.md](docs/releasing.md)). Emulator images give `/usr` a
writable development layer, so `deploy` and `qml` work as before; a
different version or slot starts from the image as built.
`tools/build.sh --version V image` builds release V, and
`tests/emu/system-update.py` runs an update and a rollback end to end.

## CI

The pipeline is plain scripts in [ci/](ci/), so it runs the same on any machine.

    ci/pipeline.sh            # lint and packages
    ci/pipeline.sh --image    # also build the QEMU image and boot-test it

## Layout

```
README.md     this file
docs/         architecture, threat model, updates, installer, porting
image/        debos recipes: rootfs and image
devices/      per-device config: qemu-virt, qemu-x86, oneplus-fajita, google-oriole
packages/     our Debian packages, each with debian/ packaging
apps/         Wild OS platform apps
tools/        build, run, flash and test scripts, and the build container
installer/    the web installer at wildos.io/install
kernel/       kernel builds and our patches, per chip
ci/           CI pipeline stages
```

## Licence

GPL-3.0, see [LICENSE](LICENSE). Packages built from other projects keep
their own licences, given in each package's `debian/copyright`.
