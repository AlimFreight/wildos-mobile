# Zignal

A Wild OS app for the Signal network, in the spirit of Molly: Signal's own
open library (libsignal) underneath, our own app on top, drawn with
Wild.Ui. Independent; not made or supported by Signal.

## How it is built

```
qml/            the screens (Wild.Ui, Conversation board)
src/            Qt: the engine bridge, notifications, the receiver mode
engine/         Rust static library, built at build time only
  src/lib.rs    a JSON command and event interface over flare-manager
  patches/      our changes to flare-backend, meant for upstream
  fetch-upstream.sh   fetches flare-backend at the pinned revision, patches it
build-env/      the build container (Qt 6.8 dev, Rust 1.100.0, protoc, clang)
```

The engine is Flare's UI-free service layer (`flare-types`,
`flare-manager`, `flare-store` from gitlab.com/schmiddi-on-mobile/flare-backend)
on presage, libsignal-service-rs and Signal's libsignal. Flare's GTK
front end is not used. Our patch adds sending edits, read receipts and typing
indicators, and backs off reconnects from 15 s to 15 minutes.

The bundle carries one binary (the Qt app with the engine linked in
statically, rustls (AWS-LC and ring) and SQLCipher inside it; libsignal-net and BoringSSL are
not built, since contact discovery (presage's `cdsi` feature) is off) and the icon and licence.
It uses the phone's Qt, Wild.Ui, Wild.Platform and OpenSSL's libcrypto
(SQLCipher's cipher provider).

Build the container and the bundle:

```sh
docker build -t wildos-zignal-build:dev -f apps/zignal/build-env/Containerfile apps/zignal/build-env
docker run --rm -v "$PWD:/src" -w /src wildos-zignal-build:dev \
    tools/wild-app-repo build --key build/keys/repo.key --out build/apps-repo \
    --badges apps/badges.json apps/calculator apps/voice-memos apps/zignal
```

The first engine build fetches about 600 crates;
set `CARGO_HOME` and `CARGO_TARGET_DIR` to a cache to keep them.

## Renaming

The name, the app id and the version live in `wildapp.json` and nowhere
else in code: CMake reads them into `branding.h`, C++ uses those macros, QML
reads them from the `Branding` singleton. The icon is `icon.svg`, used for
the Store, the launcher and in the app (it is compiled into the QML
module). To rename:

1. `wildapp.json`: `name`, `id` (a new id is a new app to the phone: data
   does not carry over), `summary` and `description`.
2. `icon.svg` if the mark changes.
3. `src/main.cpp`: the D-Bus interface name `org.wildos.Zignal.App`
   (internal, between two copies of the app; Qt needs it as a literal).
4. `NOTICE.md` and this file's title.

Nothing user-facing in `qml/` or `src/` names the app.

## Settings and servers

- `ZIGNAL_SERVERS=staging` uses Signal's staging servers, for development.
- `ZIGNAL_LOG=info` (or `debug`) turns on the engine's log on stderr.
- `zignal --keepalive-probe SECONDS` holds Signal's unauthenticated
  websocket open and exits, to measure an idle connection's cost.
- `zignal --background` (platform level 2) is the receiver: no window, Qt
  Core only, started by the runtime at login. A window's copy takes over
  from it over D-Bus (`HandOver`) and hands back with
  `Platform.startReceiver()` when it closes or has been off the screen for
  5 s (the freezer stops apps 10 s after they leave it). `--receiver` is
  the old spelling.
- `zignal --share FOLDER` opens with what a share sheet sent; the person
  picks the conversation.

## Testing with a real account

Linking (keeps your phone as the main device): open Zignal, Link to my
Signal phone, and scan the code from Signal on your phone (Settings,
Linked devices). In the emulator the code shows on the emulator's screen;
point the phone's camera at the monitor.

Registering a spare number (this phone becomes that number's main
device): enter the number, Open the check (signalcaptchas.org in a
browser), solve it, copy the `signalcaptcha://` link it ends on, paste it,
then enter the code Signal texts. Use a number that is not on Signal on
another phone, or that phone stops receiving. Signal limits how often a
number can ask for codes; space attempts out.
