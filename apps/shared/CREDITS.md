# Credits for Reel and Encore

Reel and Encore are Wild OS apps. They are not made, endorsed or approved by
YouTube or Google. "YouTube" and "YouTube Music" are trademarks of Google LLC
and are used here only to say what the apps connect to.

Both bundles are distributed under the GNU General Public License, version 3
only (GPL-3.0-only), because they contain RustyPipe, which is licensed
GPL-3.0. Their full source is in the Wild OS repository at `apps/reel`,
`apps/encore` and `apps/shared`.

## What they are built on

| Part | Licence | Where | What it does here |
|------|---------|-------|-------------------|
| RustyPipe 0.11.4, by ThetaDev | GPL-3.0 | https://codeberg.org/ThetaDev/rustypipe | Talks to YouTube's and YouTube Music's own (Innertube) API without an account: search, channels, playlists, the player and its streams, albums, artists, lyrics, radio, RSS feeds. Compiled into the app (`apps/shared/ytengine`). |
| RustyPipe's dependencies (reqwest, tokio, serde, time, quick-xml and others) | MIT or Apache-2.0 | crates.io, pinned in `apps/shared/ytengine/Cargo.lock` | HTTP, async runtime, JSON, dates. |
| Pipeline (Tubefeeder), by Julian Schmidhuber | GPL-3.0-or-later | https://gitlab.com/schmiddi-on-mobile/pipeline | The mobile Linux YouTube client whose backend showed the way: RustyPipe for YouTube, and each channel's RSS file for the subscription feed. No code copied; the approach is the same. |
| NewPipe | GPL-3.0-or-later | https://github.com/TeamNewPipe/NewPipe | The model for what a private YouTube client should do. No code used (its extractor is Java). |
| SponsorBlock, by Ajay Ramachandran | API data under CC BY-NC-SA 4.0 | https://sponsor.ajay.app | Optional, off by default: the segments Reel skips. |
| Qt 6 and FFmpeg | LGPL-3.0 / LGPL-2.1+ | the phone's platform | Interface, playback, and putting a video's picture and sound in one file. Not in the bundles. |
| Wild.Ui, and the tab bar, header, toast and note from Wild OS Photos | GPL-3.0-or-later | `packages/wild-ui`, `packages/wild-photos` | The Wild OS look. |
