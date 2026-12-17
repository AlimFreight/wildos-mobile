#!/bin/sh
# Debian (with security and stable updates) plus the Mobian archive, with
# Mobian pinned above Debian the same way Mobian's own images do it.
set -e

suite="$1"
mirror="$2"

keyring=""
for k in /usr/share/keyrings/mobian-archive-keyring.gpg /usr/share/keyrings/mobian-archive-keyring.pgp; do
    [ -f "$k" ] && keyring="$k" && break
done
[ -n "$keyring" ] || { echo "Mobian keyring not found" >&2; exit 1; }

rm -f /etc/apt/sources.list
cat > /etc/apt/sources.list.d/debian.sources <<EOT
Types: deb
URIs: ${mirror}
Suites: ${suite} ${suite}-updates
Components: main non-free-firmware
Signed-By: /usr/share/keyrings/debian-archive-keyring.gpg

Types: deb
URIs: http://security.debian.org/debian-security
Suites: ${suite}-security
Components: main non-free-firmware
Signed-By: /usr/share/keyrings/debian-archive-keyring.gpg
EOT

cat > /etc/apt/sources.list.d/mobian.sources <<EOT
Types: deb
URIs: https://repo.mobian.org/
Suites: ${suite} ${suite}-updates
Components: main non-free-firmware
Signed-By: ${keyring}
EOT

cat > /etc/apt/preferences.d/00-mobian-priority <<EOT
Package: *
Pin: release o=Mobian
Pin-Priority: 700
EOT

apt-get update
