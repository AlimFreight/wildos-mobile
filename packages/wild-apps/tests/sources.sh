#!/usr/bin/env bash
# wild-apps repo inspect, add, list and remove against a file:// site that
# tools/wild-app-repo makes, with wild-apps built for this machine. In the
# build container, from the repository's root:
#
#   echo packages/wild-apps/tests/sources.sh | tools/build.sh shell
#
# WILD_APPS=PATH uses a wild-apps already built instead.
set -euo pipefail
cd "$(dirname "$0")/../../.."

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
fails=0
ok() { echo "ok: $*"; }
bad() { echo "FAIL: $*"; fails=$((fails + 1)); }

if [ -z "${WILD_APPS:-}" ]; then
    if ! dpkg -s qt6-base-dev qt6-declarative-dev libspeechd-dev >/dev/null 2>&1; then
        apt-get update -qq
        apt-get install -y -q qt6-base-dev qt6-declarative-dev libssl-dev zlib1g-dev libspeechd-dev \
            cmake pkg-config >/dev/null
    fi
    cmake -S packages/wild-apps -B "$work/build" >/dev/null
    cmake --build "$work/build" --target wild-apps -j"$(nproc)" >/dev/null
    WILD_APPS="$work/build/wild-apps"
fi
export HOME="$work/home"
mkdir -p "$HOME"
wa() { "$WILD_APPS" "$@"; }
repo() { python3 tools/wild-app-repo "$@"; }
json() { python3 -c "import json,sys; d=json.load(sys.stdin); print($1)"; }

repo keygen "$work/keys" --repository example >/dev/null
repo synth --count 30 --out "$work/site" --key "$work/keys/signing-1.key" --cert "$work/keys/signing-1.cert" >/dev/null
repo describe --site "$work/site" --root "$work/keys/root.pub" --title "Example Apps" \
    --description "Made up apps for the test." >/dev/null
repo verify --channel stable "$work/site" >/dev/null && ok "verify against wild-repo.json's roots" || bad "verify"

kid="$(repo keyid "$work/keys/root.pub")"
out="$(wa repo inspect "$work/site")"
grep -q "Example Apps" <<<"$out" && grep -q "${kid:0:4} ${kid:4:4}" <<<"$out" \
    && ok "inspect shows the title and the fingerprint" || bad "inspect: $out"
[ ! -e "$HOME/.config/wildos/apps/repos.d" ] && ok "inspect saves nothing" || bad "inspect saved something"

wa repo add "$work/site" --fingerprint "0000${kid:4}" >/dev/null 2>&1 \
    && bad "add with the wrong fingerprint went through" || ok "add with the wrong fingerprint is refused"
wa --json repo add "$work/site" --fingerprint "$kid" | grep -q '"event":"done"' \
    && ok "add with the fingerprint shown" || bad "add"
[ -f "$HOME/.config/wildos/apps/repos.d/example.conf" ] && [ -f "$HOME/.config/wildos/apps/repos.d/example.root.pub" ] \
    && ok "entry and key saved" || bad "entry or key missing"
wa repo add "$work/site" >/dev/null 2>&1 && bad "added twice" || ok "adding again is refused"

listed="$(wa --json repo list | json '[(r["name"], r["userAdded"], r["official"], r.get("appCount")) for r in d]')"
grep -q "('example', True, False, 30)" <<<"$listed" && ok "list: $listed" || bad "list: $listed"
from="$(wa available | json 'sorted({(a["repo"], a["official"], "badges" in a) for a in d["apps"]})')"
[ "$from" = "[('example', False, False)]" ] && ok "available: 30 apps, not official, no badges" || bad "available: $from"

# A tampered index, an impersonating title and plain http never get as far as saving.
cp -r "$work/site" "$work/tampered"
sed -i '1s/"appCount":30/"appCount":31/' "$work/tampered/channels/stable/index.json"
wa repo inspect "$work/tampered" >/dev/null 2>&1 && bad "tampered index accepted" || ok "tampered index refused"
cp -r "$work/site" "$work/fake"
repo describe --site "$work/fake" --title "Wild OS Extras" >/dev/null
wa repo inspect "$work/fake" >/dev/null 2>&1 && bad "a Wild OS title accepted" || ok "a Wild OS title is refused"
wa repo inspect http://apps.example.org/ >/dev/null 2>&1 && bad "plain http accepted" || ok "plain http is refused"

# An app installed from it stays and is named when the source goes.
mkdir -p "$HOME/.local/share/wildos/apps/org.example0.Notes0"
printf example > "$HOME/.local/share/wildos/apps/org.example0.Notes0/repo"
out="$(wa --json repo remove example)"
grep -q 'org.example0.Notes0' <<<"$out" && ok "remove names the app that stays" || bad "remove: $out"
[ -d "$HOME/.local/share/wildos/apps/org.example0.Notes0" ] && ok "the app stays installed" || bad "the app went"
[ -z "$(ls -A "$HOME/.config/wildos/apps/repos.d")" ] && [ ! -e "$HOME/.cache/wildos/apps/repos/example" ] \
    && ok "entry, key and cache gone" || bad "left behind: $(ls -A "$HOME/.config/wildos/apps/repos.d")"
[ "$(wa --json repo list | json 'len([r for r in d if r["name"] == "example"])')" = 0 ] \
    && ok "no longer listed" || bad "still listed"
wa repo remove example >/dev/null 2>&1 && bad "removed twice" || ok "removing again is refused"

[ "$fails" = 0 ] || { echo "sources: $fails failed"; exit 1; }
echo "sources: all passed"
