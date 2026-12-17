# Custom repositories

Anyone can host a repository of Wild OS apps, and anyone can add one to
their phone (D106). The Store calls them sources: Store settings, Sources,
Add source. This page is for whoever runs one: what the site serves, how
the keys work, and how to build and publish it with `tools/wild-app-repo`.
The format underneath is the one Wild OS's own Store uses (docs/platform.md,
"Repositories"); hosting and key handling are in docs/store-hosting.md.

## What the phone does with it

1. The person types or pastes your address. The phone fetches
   `ADDRESS/wild-repo.json`, then your revocation list and the channel's
   index, and checks the index against the root keys `wild-repo.json`
   names, exactly as it checks Wild OS's own. Nothing is saved yet.
2. The phone shows your title, how many apps you list and the
   **fingerprint of your root key**, with a warning that your apps are not
   checked by Wild OS. The person checks that fingerprint against the one
   you gave them somewhere else: your website, your git repository's
   README, a message.
3. Add pins that root key. From then on every index, revocation list and
   bundle signature from your site must verify against it, under the same
   rules as Wild OS's (docs/store-hosting.md, "Keys"): certified signing
   key, rising sequence, not expired, not revoked.

`wild-repo.json` is not signed. It does not need to be: it only says which
key to trust, and the person decides that by the fingerprint, the first
time. After that the phone never reads it again, so changing it later
changes nothing on phones that already added you.

What the phone refuses:

- an address that is not `https://` (a plain http page could have its key
  swapped by anyone on the way);
- a name or title that belongs to a source that comes with the phone, or a
  title that starts with Wild OS;
- a channel index that does not verify against the roots you name, or
  that is signed for another repository name than yours.

What people see:

- every app from your source says "From YOUR TITLE" in its row and on its
  page, and never carries a Wild OS badge, whatever your index says;
- if you and Wild OS list the same app id, the Store shows Wild OS's;
- an app installed from your source updates only from your source (or from
  Wild OS, if Wild OS lists it), so another source cannot take it over by
  listing the same id;
- removing your source takes your apps out of the Store. Apps already
  installed from it stay, with their data, and get no more updates.

## What a site serves

What `tools/wild-app-repo publish` writes, served as static files from any
host over HTTPS:

```
wild-repo.json                      what the site is and which root keys sign it
channels/stable/index.json          the signed catalogue phones follow
channels/staging/index.json         optional, a second channel
channels/CH/history/SEQUENCE.json   every index published, for rollback
shards/SHA256.json.gz               the catalogue in pieces, named by hash
bundles/ID-VERSIONCODE.wapp         app bundles, never replaced
bundles/ID-VERSIONCODE.wapp.KEYID.sig   each bundle's signature
icons/SHA256.svg, screenshots/SHA256.png
keys/revocations.json               signing keys your root has revoked, once you revoke one
```

The address people type is the directory that holds `wild-repo.json`. It
can be a whole domain (`https://apps.example.org/`) or a path on one
(`https://example.org/wildos/`).

## wild-repo.json

```json
{
  "format": 1,
  "type": "org.wildos.apps.repository",
  "name": "example",
  "title": "Example Apps",
  "description": "Small tools for Wild OS, built from source on our own machines.",
  "homepage": "https://example.org/apps",
  "channels": ["stable"],
  "roots": ["-----BEGIN PUBLIC KEY-----\nMCowBQYDK2VwAyEA...\n-----END PUBLIC KEY-----\n"],
  "mirrors": ["https://mirror.example.net/example/"]
}
```

| Field | Needed | What it is |
|---|---|---|
| `format`, `type` | yes | 1 and `org.wildos.apps.repository` |
| `name` | yes | 2 to 40 lower case letters, digits and dashes. The phone keeps your source under this name, and it must match the `--repository` your signing key was certified for |
| `title` | yes | What the Store shows, up to 48 characters |
| `roots` | yes | One to four Ed25519 root public keys, PEM. List two while you phase a new root in |
| `channels` | no | The channels you publish; a phone follows `stable` if it is there |
| `description` | no | A sentence or two, up to 300 characters, shown before adding |
| `homepage` | no | An https page about the source |
| `mirrors` | no | Other copies of the site, tried in order when yours fails. They are trusted with nothing |

`publish` and `describe` write it for you and keep `channels` up to date.

## Keys

The same three as Wild OS's, on a smaller scale:

- the **root** key stays offline. Its public half is what phones pin, and
  its fingerprint is what you publish for people to check. It certifies
  signing keys and signs revocation lists;
- a **signing key** on the machine that publishes, certified by the root
  for a year at a time, signs indexes and bundles;
- a **revocation list**, signed by the root, retires a signing key you have
  lost.

A phone that added you knows only the roots it saw then. If you ever need a
new root, people have to remove your source and add it again, so keep the
root somewhere you will not lose it. docs/store-hosting.md has the full
handling: the ceremony, rotating the signing key, what to do when a key
may be compromised.

## Step by step

From a checkout of wildos-mobile, where the apps can be built (the build
container has everything: `tools/build.sh shell`).

1. Make the root on a machine that stays offline, and a signing key on the
   one that publishes:

   ```
   tools/wild-app-repo root-keygen keys/root.key
   tools/wild-app-repo signing-keygen keys/signing-1.key
   ```

2. Certify the signing key with the root, naming your repository. The name
   is signed into the certificate, so it has to be the one you keep:

   ```
   tools/wild-app-repo certify --root keys/root.key --pub keys/signing-1.pub \
       --serial 1 --repository example --out keys/signing-1.cert
   ```

   For a first try, `tools/wild-app-repo keygen build/keys/example
   --repository example` makes all three in one go. Not for real use: the
   root is on the same machine as everything else.

3. Build your apps (docs/platform.md, "Building apps"). Each one is built
   twice and marked reproducible only if both builds match:

   ```
   tools/wild-app-repo build --out stage path/to/my-app
   ```

4. Publish the channel and write `wild-repo.json`. `--root` is the root's
   public half; give it, `--title` and the rest the first time, after that
   a plain publish keeps the file current:

   ```
   tools/wild-app-repo publish --site site --channel stable \
       --key keys/signing-1.key --cert keys/signing-1.cert \
       --title "Example Apps" --root keys/root.pub \
       --description "Small tools for Wild OS." --homepage https://example.org/apps \
       stage
   ```

   It prints the root key's fingerprint:

   ```
   wild-repo.json: Example Apps, root key 3e45 69fc ce3f c2fb ...
   ```

   Put that line where people can find it apart from the site itself. If
   someone ever takes over your host, the fingerprint is what stops them.
   `tools/wild-app-repo describe --site site` changes the title,
   description, homepage or mirrors without publishing.

5. Check it the way a phone adding it would, then upload `site/` to your
   host:

   ```
   tools/wild-app-repo verify --channel stable site
   ```

6. Re-sign at least every week, or phones refuse the index once it is 30
   days old:

   ```
   tools/wild-app-repo resign --site site --channel stable \
       --key keys/signing-1.key --cert keys/signing-1.cert
   ```

## Trying it on a phone

The Store's Add source page runs these; they work from a terminal too:

```
wild-apps repo inspect https://example.org/apps/     what the site says, checked
wild-apps repo add https://example.org/apps/         add it (--channel staging for another channel)
wild-apps repo list                                  every source on the phone (--json for the Store)
wild-apps repo remove example                        remove it; its apps stay installed
```

A local copy works the same with a path: `wild-apps repo add
/home/wild/site/`. A source added this way lives in
`~/.config/wildos/apps/repos.d/NAME.conf` with its root key beside it as
`NAME.root.pub`. Sources that come with the phone are in
`/usr/share/wild-apps/repos.d` and `/etc/wild-apps/repos.d`, and cannot be
removed from the phone.
