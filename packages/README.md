# Packages

Each of our Debian packages lives in its own directory with `debian/`
packaging, and `tools/build.sh packages` builds every directory that has one.
Upstream packages are never patched in place; patches are carried in our own
packaging or sent upstream.

| Package | What | Milestone |
|---------|------|-----------|
| `wildos-mobile-base` | Hardening defaults, Kicksecure packages, sysctls, nftables, USBGuard | M2 |
| `wildos-mobile-branding` | Plymouth theme, wallpapers, icon theme, fonts | M3 |
| `wild-shell` | The Qt 6 / QML shell on Phoc | M4 |
| `wild-compositor` | Phoc 0.46 fork with the shell's live window controls, off by default (D48) | M5 |
| `wild-keyboard` | On-screen keyboard (Qt, Wayland input method) and the Qt input context apps use | M6 |
| `wild-apps` | Phone, Messages, Settings, Camera, Photos and the rest | M6 |
| `wild-store` | Store front end and repo config | M7 |
| `libcamera` | libcamera 0.7.2 with the Pixel 6 (gs101) camera patches, replacing Debian's 0.4 under Debian's package names | M5 |
| `wildos-fingerprint` | Pixel 6 fingerprint: Google's HAL from the owner's factory image in a sandbox, bridged to fprintd (devices/google-oriole/fingerprint) | M5 |
| `wildos-link` | The phone link daemon from the desktop repo, packaged as a system service (docs/phone-link.md) | Phone link |
| `wild-link` | The phone link's feature modules in the session: notifications, texts, calls, clipboard, files, hotspot, find my phone, media, battery | Phone link |
| `libfprint` | Debian's libfprint 1.94.9 with the `omamobile_udfps` driver, `libfprint-2-2` only, as `+wildos1` | M5 |
| `libssc` | Debian's libssc 0.4.4 for trixie, without the mock server and tests: `libssc2`, `libssc-dev` and `ssccli`, as `+wildos1` | M5 |
| `iio-sensor-proxy` | Debian's iio-sensor-proxy 3.9 with the Qualcomm SSC drivers, replacing trixie's 3.7, for the OnePlus 6T's sensors behind the SLPI | M5 |
| `neard` | Debian sid's neard 0.20 built for trixie (which has none), `neard` and `neard-tools`, as `+wildos1`; polling is left to wildos-nfc | M5 |
| `wildos-nfc` | NFC tags in the session: polls through neard only while unlocked with the screen on, and offers to open, call, join, save or copy what a tag holds | M5 |

Directories are created when their milestone starts, not before.
