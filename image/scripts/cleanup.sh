#!/bin/sh
set -e

apt-get -y autoremove --purge
apt-get clean
rm -rf /var/lib/apt/lists/*

# Every installed image gets its own machine ID on first boot.
rm -f /var/lib/dbus/machine-id
echo uninitialized > /etc/machine-id

# A machine ID of "uninitialized" makes systemd treat the first start as a
# first boot, and then it enables every unit its presets allow, Debian's
# being "enable everything". The image's own /etc already says what runs:
# on a new 6T the preset switched on rmtfs-dir, which took the modem's
# file service with an empty directory, so the modem crashed over and over
# and Wi-Fi, which runs on it, never came up. Nothing is enabled that way.
mkdir -p /usr/lib/systemd/system-preset
printf '# Units are enabled by the image, never by presets at first boot.\ndisable *\n' \
    > /usr/lib/systemd/system-preset/00-wildos.preset

# rmtfs-dir serves the modem files from a directory, for phones whose
# modem has no partitions; ours read the partitions (rmtfs.service). It is
# removed too, so a phone that got it enabled at first boot stops starting
# it with its next update.
rm -f /usr/lib/systemd/system/rmtfs-dir.service
