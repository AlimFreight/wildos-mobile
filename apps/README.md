# Apps

Wild OS platform apps built from this repository (docs/platform.md). Each
directory is one app: `wildapp.json` (its manifest), `icon.svg`, optional
`screenshots/`, and a CMake project that installs `bin/` and `share/`.

| App | Id | Permissions |
|-----|----|-------------|
| calculator | org.wildos.Calculator | none |
| voice-memos | org.wildos.VoiceMemos | microphone (asked at first use), audio |
| chat (Tellygram, a Telegram client; see apps/chat/README.md) | org.wildos.Chat | network, notifications, audio, files:pictures, files:videos, files:downloads; camera and microphone asked at first use |
| zignal (Zignal, a Signal network client; see apps/zignal/README.md) | org.wildos.Zignal | network, notifications, audio, files:pictures, files:videos; microphone asked at first use |
| authenticator (sign-in codes on Aegis' vault format, Keysmith's OATH code; see its CREDITS) | org.wildos.Authenticator | files:documents (no network) |
| vpn (Riseup through Bitmask's provider logic, and any WireGuard or OpenVPN file; see its CREDITS) | org.wildos.Vpn | network, files:downloads; vpn (proposed level 2) asked at first connect |
| reel (Reel, YouTube without an account, on RustyPipe; see apps/shared/CREDITS.md) | org.wildos.Reel | network, audio, files:videos |
| encore (Encore, YouTube Music without an account, on RustyPipe) | org.wildos.Encore | network, audio |
| maps (Maps, offline OpenStreetMap on the CoMaps engine; see apps/maps/README.md and NOTICE) | org.wildos.Maps | network, audio; location asked at first use |
| browser (Browser, KDE Angelfish's engine with Brave's adblock-rust; needs QtWebEngine, proposed level 2; see apps/browser/README.md) | org.wildos.Browser | network, audio, files:downloads, notifications (only for sites the person allows); camera, microphone and location asked per site, then by the shell |
| terminal (Terminal, bash and ssh in the app's sandbox on libvterm; no root; see its CREDITS) | org.wildos.Terminal | network, files:documents, files:downloads, files:music, files:pictures, files:videos |

`shared/` is not an app: the YouTube engine (`shared/ytengine`, Rust, with
its own build container in `build-env/`) and the C++ and QML pieces Reel and
Encore share (`shared/media`). Build them with that container: it adds
Rust and FFmpeg's headers to the usual Qt build tools.

`badges.json` holds what Wild OS says about them that a build cannot
know: the featured app, the curated list, and the date a person tested
each one on Wild OS.

An app can also be a recipe for source kept elsewhere: `wildapp.json`,
`icon.svg` and `source.json` (`{"git": URL, "commit": FULL_SHA, "path":
DIR}`), built at exactly that commit.

Build, test, sign and publish them all (docs/store-hosting.md):

```sh
ci/stages/store.sh --promote          # to build/store-host by default
python3 -m http.server 8766 --directory build/store-host   # 10.0.2.2:8766 from QEMU
```
