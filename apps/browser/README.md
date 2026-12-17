# Browser

Wild OS's web browser (`org.wildos.Browser`), with Brave's privacy model: ads
and trackers blocked by Brave's own engine, HTTPS only, third-party cookies
refused, fingerprinting defences, private tabs, and nothing sent home.

Proposed names: **Browser** (plain, like the other system
apps), **Wild Browser**, or **Roam**. Not "Brave" or "Angelfish": both are
other projects' names.

## Where it comes from

Browser is a port of **KDE Angelfish** (https://invent.kde.org/network/angelfish,
commit 3f651a7d565d0352c913fc8d8dfdfbb031386394), the mobile Linux browser
built on QtWebEngine and Brave's adblock-rust. Its engine layer is kept; its
Kirigami interface is replaced with Wild.Ui.

| Angelfish | Here | What changed |
|-----------|------|--------------|
| `src/rs/adblock` (cxx bridge to adblock-rust) | `rs/adblock` | Reused. Builds the engine from a list of files; adds Ed25519 checking for the filter channel; rule count; no debug rule text (saves memory) |
| `src/adblockurlinterceptor.*` | `src/shield.*` | Reused for blocking and cosmetic filters. Adds per-site counts, per-site shields down, HTTPS-only upgrades, the Sec-GPC header; the engine loads on a thread and is cached |
| `src/adblockfilterlistsmanager.*` | `src/filterlists.*` | Rewritten: lists come only from the signed Wild OS channel, never from their publishers or Brave |
| `lib/angelfishwebprofile.*` | `src/profile.*` | Reused for the interceptor, downloads and notifications; KNotification replaced by `org.freedesktop.Notifications`; adds the privacy defaults (cookie filter, user agent and client hints, one language, no spell check service) |
| `lib/dbmanager.*`, `lib/bookmarkshistorymodel.*`, `lib/browsermanager.*`, the SQL migration | `src/storage.*`, `migrations/init.sql` | Same schema and queries; FutureSQL and QCoro dropped for plain Qt Sql |
| `lib/tabsmodel.*` | `src/tabsmodel.*` | Reused; desktop and developer-tool state dropped; tab thumbnails added; private tabs never written |
| `lib/downloadmanager.*`, `src/downloadsmodel.*` | `src/downloads.*` | Merged; files go to Downloads under a name that never replaces another |
| `lib/urlutils.*` | `src/web.*` | Reused, plus what Kirigami gave (clipboard, sizes) and the upload file list |
| `lib/contents/ui/WebView.qml` | `qml/WebView.qml` | Load handling, history, cosmetic filtering, certificate errors and find kept; Kirigami dialogs replaced by signals the browsing screen answers with Wild.Ui sheets; the permission API moved to Qt 6.8's `WebEnginePermission` |
| `src/main.cpp` | `src/main.cpp` | Start-up kept; KAboutData, KCrash (a crash reporter), KDBusService and Kirigami removed; Chromium's own network calls switched off; Chromium told to lay pages out as on a phone (the viewport tag, touch events) |
| All other QML (`Mobile.qml`, `Tabs.qml`, `Navigation.qml`, settings pages, sheets) | `qml/*` | Rewritten in Wild.Ui to the boards |
| Web apps, reader mode (DOM distiller), print preview, developer tools, haptics | | Not ported |

KDE Frameworks and other dependencies dropped: Kirigami, Kirigami Addons,
KI18n, KConfig, KCoreAddons, KDBusAddons, KWindowSystem, KNotifications,
KCrash, Purpose, FutureSQL, QCoro, Qt Widgets, Qt Feedback. What remains
beyond platform level 1 is QtWebEngine (the level 2 proposal in
docs/platform.md), and Qt Sql with its SQLite driver and Qt DBus, both
already on the image.

## Licences

| Part | Licence |
|------|---------|
| Code from Angelfish | GPL-2.0-or-later (most files), LGPL-2.0-only (`tabsmodel`), LGPL-2.0-or-later (`main.cpp`) |
| Wild OS code | GPL-3.0-or-later |
| adblock-rust (Brave), linked statically | MPL-2.0 |
| Other Rust crates (cxx, ed25519-dalek, sha2 and their dependencies) | MIT or Apache-2.0, BSD-3-Clause (curve25519-dalek, ed25519-dalek) |
| EasyList, EasyPrivacy (`filters/`) | GPL-3.0-or-later or CC-BY-SA-3.0, by the EasyList authors; shipped unchanged under GPL-3.0-or-later |
| QtWebEngine and Chromium | LGPL-3.0 / BSD-3-Clause, part of the platform, not the bundle |

The whole is distributed under GPL-3.0-or-later; the bundle's licence field
is `GPL-3.0-or-later AND MPL-2.0`. Texts are in `LICENSES/` and go into the
bundle under `share/licenses`.

## Building

Needs QtWebEngine development files and Rust 1.88 or later (adblock-rust
0.13); `build-env/Containerfile` has both:

```sh
docker build -f apps/browser/build-env/Containerfile -t wildos-browser-build:dev apps/browser/build-env
docker run --rm -v $PWD:/src -w /src wildos-browser-build:dev \
    tools/wild-app-repo build --out build/browser/stage apps/browser
```

`tests/test_engine.cpp` (run by the build) checks site grouping, address
parsing, the Ed25519 check against RFC 8032 and that the shipped lists
block known ad and tracker addresses.

## The filter channel

`tools/publish-filters --key KEY --out DIR` fetches EasyList and EasyPrivacy
on a Wild OS machine, writes `index.json` with each list's SHA-256 and signs
it with Ed25519. Phones fetch `index.json`, `index.json.sig` and the lists
from the channel URL (`WILD_FILTER_CHANNEL`), check the signature against
the key built in (`WILD_FILTER_KEY`), refuse an index older than the one in
use, check every list's hash, and swap the set in atomically. They check
about once a week while Browser is open, or when asked in Settings. Without
a key at build time the app keeps the lists in the bundle.
`tools/publish-filters --snapshot` refreshes those bundled lists.

## Measured in the emulator

x86 guest with 2.5 GB, software rendering, QEMU user networking, on a host
running about ten other agents (load average 25 to 120), so treat times as
upper bounds; the phone needs its own run.

| What | Result |
|------|--------|
| Bundle | 2.82 MB download, 7.95 MB installed (4.2 MB program with adblock-rust, 3.6 MB filter lists) |
| Start, warm (to first frame / DuckDuckGo loaded) | 0.99 s / 2.8 s on a quiet host; 1.5 to 5 s / 5.4 to 10 s under load |
| Start, cold (caches dropped) | 9.7 to 23 s to first frame under load |
| Memory, one idle tab (PSS of all processes) | 396 MB |
| Memory, five pages open | 861 MB |
| Page loads (navigation to load finished) | Wikipedia article 11.5 s, GitHub 6.5 s, The Independent 6.6 s, BBC News 30 s, The Guardian 37.6 s, CNN 31 s |
| Ads and trackers blocked per page (consent banners not answered) | The Independent 24 (Google Tag Manager, DoubleClick, Google ad syndication, Chartbeat, Crazy Egg, DoubleVerify and more), The Guardian 11, BBC News 8, GitHub 9, CNN 5, DuckDuckGo results page 38 |
| Wakeups | idle on BBC News in front: 1,572 context switches a minute; under home, frozen by wildos-perfd: 0, and it resumes on the page when opened |
| Calls home | none: 200 s of tcpdump with Browser open on a blank tab showed no DNS query and no new connection (build/browser/idle-capture.txt) |

Measuring mode: `wild-apps run org.wildos.Browser -- env
WILD_BROWSER_T0=$(date +%s%3N) "WILD_BROWSER_MEASURE=URL..."
[WILD_BROWSER_MEASURE_TABS=1] /app/files/bin/wild-browser` prints
`measure:` lines (first frame, each load, blocked count) on stderr.

## Not done yet

- The camera does not reach websites: the sandbox has no camera and level 1
  has no frame API. Sites get "no camera".
- Microphone capture for sites uses the sound server socket the `audio`
  permission already opens; Browser asks first, but the platform does not
  enforce it (known gap in docs/platform.md). In the emulator there is no
  microphone, so sites are refused at once.
- Location goes through the broker (the plugin is loaded and the shell's
  prompt shows), but the emulator has no location source, so sites get an
  error.
- File uploads offer only the Downloads folder until the platform has a
  file picker that reaches out of the sandbox.
- Share offers Copy, and Save to Files and Print both save the page as a
  PDF in Downloads; sharing to people and apps waits for the share service.
- Tapping web content sometimes raises the keyboard when Browser is started
  from a terminal rather than the launcher; not seen from the launcher.
- Back from the screen edge could not be tried: this image's shell does not
  claim the edges. The Back key (and Esc) goes back through the page's
  history and closes Browser on the first page.
- No reader mode, web apps, print preview or developer tools (Angelfish
  has them).
- `siteOf` groups subdomains with a short rule (co.uk, com.au), not the
  public suffix list.
