# Zignal: licence and credits

Zignal, a Wild OS app for the Signal network.
Copyright (C) 2026 Wild OS

This program is free software: you can redistribute it and/or modify it
under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, version 3 only (AGPL-3.0-only). It is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See LICENSE for the full text.

Zignal is independent. It is not made, endorsed or supported by Signal
Technology Foundation or Signal Messenger LLC. "Signal" is their trademark.

## Built on

| Work | Licence | Use |
|------|---------|-----|
| libsignal, Signal Messenger LLC (github.com/signalapp/libsignal) | AGPL-3.0-only | the Signal protocol, zkgroup, account keys, the network layer |
| libsignal-service-rs, the Whisperfish developers | AGPL-3.0-only | Signal's service API |
| presage, Gabriel Féron and contributors | AGPL-3.0-only | registration, linking, sending, receiving, the SQLCipher store |
| flare-backend (flare-types, flare-manager, flare-store), Julian Schmidhuber and contributors | AGPL-3.0-only | the service layer this app drives, with Zignal's patches in engine/patches |
| rustls with aws-lc-rs and ring (via reqwest) | Apache-2.0, ISC, MIT and OpenSSL (AWS-LC) | TLS to Signal's servers |
| SQLCipher, Zetetic LLC | BSD-3-Clause | the encrypted database |
| curve25519-dalek, RustCrypto and the other Rust crates in engine/Cargo.lock | MIT or Apache-2.0 (each crate's own) | as listed there |
| Qt 6, The Qt Company | LGPL-3.0 | from the phone, not in the bundle |
| OpenSSL libcrypto | Apache-2.0 | from the phone, not in the bundle |

The Conversation screens follow the Wild OS design boards and reuse code
from Wild OS Messages (GPL-3.0-or-later, Wild OS), which may be combined
with AGPL-3.0 code under section 13 of both licences.
