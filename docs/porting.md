# Porting apps to Wild OS

Wild OS apps are platform apps (docs/platform.md): small bundles built
against the phone's Qt 6 and Wild.Ui, in a sandbox, asking for as little
as they can. Porting here means taking the part of an upstream app that
took years to get right (the engine: protocols, parsers, sync, playback)
and giving it a Wild OS front end and a Wild OS package. We do not run
desktop apps as they are, and we do not bring their toolkits along.

## How to port an app

1. **Pick the upstream for its engine, not its looks.** Prefer Qt or plain
   C/C++ libraries with a licence we can ship (GPL, LGPL, MIT, BSD, MPL).
   GTK apps are references for behaviour only: GTK is not on the platform.
   KDE's phone apps (Kirigami) are the closest fit: their C++ models usually
   lift out cleanly; Kirigami itself is not on the platform, so their QML is
   rewritten.
2. **Split engine from interface.** Keep the upstream's C++ models and
   services as a private library inside the bundle (`files/lib`), written
   against Qt Core, Network, Sql or Multimedia only. Anything that needs a
   desktop service (Akonadi, Baloo, KWallet, GNOME keyring, Tracker) is
   replaced or left out.
3. **Draw it with Wild.Ui.** Screens follow the design canvas where it has a
   board, and Wild.Ui's pages, rows, sheets and buttons where it does not.
4. **Ask for the least.** Every permission is in the manifest with a plain
   reason in `uses`. Camera, microphone and location go through
   Wild.Platform at the moment of use, never at start.
5. **Package and test.** `wildapp.json`, `icon.svg`, screenshots; build
   with `tools/wild-app-repo`; install from the development repository in
   the emulator; check the sandbox with `wild-apps run ID -- sh`. Only a
   person who used it writes the `tested` date in `apps/badges.json`.
6. **Send changes upstream** where they are not Wild OS specific (bug
   fixes, a separated engine), and record any fork in docs/decisions.md.

## What the platform still needs

Several apps below wait on a platform service more than on their own code.
These belong in platform level 2, so that apps share one implementation
and one permission each:

| Service | For | Notes |
|---------|-----|-------|
| Alarms that wake the phone | Clock, Calendar | an RTC wake through logind or systemd timers, owned by the system, asked for by apps |
| Contacts and calendar data | Contacts, Calendar, Phone, Messages, Mail | Evolution Data Server behind a Wild OS D-Bus API with per-app permission (`contacts`, `calendar`) |
| Open with and share | Files, Mail, Photos, every app | the share sheet as a service, and "open this file with" between sandboxes (the document portal mounted in) |
| Media sessions | Music, Podcasts | let an app own `org.mpris.MediaPlayer2.ID` through the D-Bus filter so the lock screen and shade show it |
| Background work | Podcasts, Mail, Weather | scheduled, battery-aware jobs run by the runtime, not by apps staying open |
| Web engine | Browser, Mail, help pages | QtWebEngine as a platform module (about 200 MB, once, updated with the phone) |
| Accounts | Mail, Calendar, Contacts | one place to sign in to an IMAP or CalDAV account, credentials kept by the system |

## Candidates, easiest first

Effort is for one person who knows Qt, including the front end to the
boards' standard, packaging and testing; it does not include the platform
services above.

| App | Upstream to start from | What it needs | Effort |
|-----|------------------------|---------------|--------|
| Calculator | done: `apps/calculator` (ours) | nothing; no permissions | done |
| Notes | ours; Markdown files in the app's home (reference: GNOME's Iotas for behaviour) | nothing at first; `files:documents` to export | 1 week |
| Clock | KClock (KDE, Qt, GPL) for timers, stopwatch and world clock | the alarm service to ring with the screen off; notifications | 1 to 2 weeks, plus the alarm service |
| Weather | KWeatherCore (KDE, Qt, LGPL; MET Norway forecasts, no key) | `network`; `location` through the broker, or a city typed in | 1 to 2 weeks |
| Podcasts | Kasts (KDE, Qt, GPL): feed parsing, SQLite library, downloads | `network`, `audio`; media sessions; background downloads | 3 to 4 weeks |
| Music | Elisa (KDE, Qt, LGPL) for the library and playback, without Baloo | `files:music`, `audio`; media sessions | 3 to 4 weeks |
| Files | ours, on QFileSystemModel; Index (Maui, Qt) as a reference | all five `files:*` folders; open with and share; trash | 3 weeks, plus open with |
| Contacts | ours, on the contacts service (vCard in EDS); KPeople as a reference | the contacts service and its permission | 2 weeks, plus the service |
| Calendar | ours on the calendar service; Merkuro (KDE) for behaviour, not code, because it needs Akonadi | calendar service, alarms, CalDAV through accounts | 6 weeks, plus the services |
| Maps | Pure Maps (Qt/QML, GPL) with MapLibre Native Qt for drawing; OSM Scout Server or online Valhalla for routing | `network`, `location`; offline map downloads in the app's home (hundreds of MB, by choice) | 6 to 8 weeks |
| Mail | Trojitá's IMAP engine (Qt, GPL, little maintained) or KDE's KIMAP and KMime without Akonadi | accounts, background sync, the web engine for HTML mail (with remote content off by default) | 10 weeks or more |
| Browser | Angelfish (KDE, QtWebEngine) as the reference | the web engine as a platform module, downloads to `files:downloads`, camera, microphone and location for sites through the broker | 10 weeks or more, most of it making the web engine a safe platform part |

## Why this order

The first five are small, self-contained and show the platform working
end to end (an app with no permissions, one with the network, one that asks
for location, two that play sound). The middle group needs one platform
service each; building the service together with its first app keeps the
service honest. Mail and Browser are the hardest, because the web engine
is large, security-critical and has to be shared rather than bundled, and
mail needs accounts and background sync done right before it is worth
having.
