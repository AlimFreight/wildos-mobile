#!/bin/sh
# The start-up animation is wildos-mobile-branding's Plymouth theme, set when
# that package installs at the image stage.
set -e

echo "$1" > /etc/hostname
printf '127.0.0.1\tlocalhost\n127.0.1.1\t%s\n' "$1" > /etc/hosts

# systemd-firstboot asks questions on a console nobody can type into.
systemctl mask systemd-firstboot.service
