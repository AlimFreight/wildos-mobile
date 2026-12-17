#!/bin/sh
set -e

apt-get -y autoremove --purge
apt-get clean
rm -rf /var/lib/apt/lists/*

# Every installed image gets its own machine ID on first boot.
rm -f /var/lib/dbus/machine-id
echo uninitialized > /etc/machine-id
