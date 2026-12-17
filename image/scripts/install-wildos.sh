#!/bin/sh
# Installs our packages (built by tools/build.sh packages) and what the
# encrypted root needs to unlock at boot.
set -e
export DEBIAN_FRONTEND=noninteractive

# libcamera-dev is only for building against our libcamera. oriole-modem
# (wild-cbd, D110) boots the Pixel's modem and goes on the Pixel only: $1 is
# the image's RAUC compatible, wildos-mobile-<device>.
skip="-e /libcamera-dev_"
case "${1:-}" in *-google-oriole) ;; *) skip="$skip -e /oriole-modem_" ;; esac
# shellcheck disable=SC2086
debs="$(ls /var/cache/wildos-debs/*.deb | grep -v $skip)"

# shellcheck disable=SC2086
apt-get install -y --no-install-recommends $debs cryptsetup-initramfs
rm -rf /var/cache/wildos-debs
