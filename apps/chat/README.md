# Tellygram

A Telegram client for Wild OS, built on TDLib, Telegram's own client
library. A platform bundle (docs/platform.md): app id `org.wildos.Chat`,
binary `wild-chat`, Wild.Ui front end, TDLib linked in.

It is an unofficial app. Telegram's API terms (https://core.telegram.org/api/terms)
say a client must get its own api_id (2.1), tell people it uses the
Telegram API in its store description and any intro (2.2), not put
"Telegram" in its title (2.3), not use Telegram's logo (2.4), and, if it
shows channels, show Telegram's sponsored messages there (3.3). The app does
all five: its own credentials (below), "unofficial app that uses the
Telegram API" in the Store description, the sign-in screen and Settings, its
own icon, and sponsored messages labelled as such in channels. It must also
not get in the way of Telegram's basics (1.4): it reports reads and views
truthfully, sends typing, and keeps self-destructing messages as TDLib
handles them.

## Renaming

The name, summary and description are in `wildapp.json` and nowhere else:
CMake reads `name` and `version` from it into the binary, and every screen
says `App.name`. The icon is `icon.svg`. To rename, change those two files
and bump `version` and `versionCode`. The app id (`org.wildos.Chat`), the
directory and the binary name stay, so a rename never moves anyone's chats.

## Telegram API credentials

Telegram gives every app an `api_id` and `api_hash`. They are not secret in
the cryptographic sense (every client carries them), but they identify Wild
OS to Telegram, and Telegram can revoke them if the app misbehaves. Never
borrow another app's, and never put Wild OS's into this repository.

Getting Wild OS's own, once:

1. On a phone with Telegram, sign in to https://my.telegram.org with the
   number that should own the app (Wild OS's, not a personal one if that can
   be avoided; whoever holds that number can change or revoke the key).
2. Open "API development tools" and fill in the form: App title
   `Tellygram`, short name `tellygram`, URL the Wild OS site, platform
   "Other", description "Unofficial Telegram client for Wild OS phones".
3. Telegram shows `App api_id` (a number) and `App api_hash` (32 hex
   characters). Keep both in the release secrets store, next to the app
   repository signing key's procedure (docs/platform.md), not in git.
4. The same page lists Telegram's test and production server addresses;
   TDLib knows them already, nothing to copy.

Building with them:

```sh
WILD_CHAT_API_ID=123456 WILD_CHAT_API_HASH=0123456789abcdef0123456789abcdef \
    tools/wild-app-repo build --key build/keys/repo.key --out build/apps-repo apps/chat
```

(`-DWILD_CHAT_API_ID=` and `-DWILD_CHAT_API_HASH=` on a plain CMake build do
the same.) Without them the app builds, installs and opens on a "Not set up
yet" screen, and makes no network connection at all.

`-DWILD_CHAT_TEST_DC=ON` builds against Telegram's test servers, which take
the same credentials. Test accounts there use numbers of the form
`99966XYYYY` (X the test server, 1 to 3) and the code is that X repeated
five times; nothing on the test servers reaches real chats. Use it for
automated sign-in tests once credentials exist.

## Building

Inside the build environment in `build-env/Containerfile` (Qt 6.8 dev
packages, gperf, OpenSSL, zlib and Opus headers):

```sh
docker build -t wildos-chat-build -f apps/chat/build-env/Containerfile apps/chat/build-env
docker run --rm -v "$PWD":/src wildos-chat-build tools/wild-app-repo build \
    --key build/keys/repo.key --out build/apps-repo --badges apps/badges.json apps/chat
```

TDLib is built from source as part of every build (`cmake/tdlib.cmake`):
the commit that set version 1.8.70, checked by the SHA-256 of its archive.
It takes about ten minutes on 12 cores, and the repository tool builds every
app twice to check the two builds match. For working on the app, build
TDLib once and point at it: `-DTDLIB_PREFIX=/path/to/td-install`.

## Running

`wild-chat --demo` shows the Conversation board's people and messages from
memory, sends nothing and says "(demo)" in its title. `--start conversation`
(or `group`, `photos`, `channel`, `settings`, `archive`) opens that screen
first, for screenshots. `--background` runs without a window to receive
messages (docs/decisions.md D89).
