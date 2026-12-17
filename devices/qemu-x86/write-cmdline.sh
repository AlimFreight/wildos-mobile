#!/bin/sh
# The kernel command line, without the root: tools/wild-release adds the
# data partition and the system image's hash when it makes the boot image.
# The serial port is the last console, so systemd writes its status there
# and never on the screen.
#
# Crash logs: memmap reserves 1 MiB at 768 MiB (well below where QEMU puts
# the initramfs) and ramoops keeps its records there; QEMU leaves guest RAM
# intact across a reboot. A panic reboots after 10 s (Debian's kernel would
# otherwise wait forever).
set -e

echo "quiet splash loglevel=3 \
vt.global_cursor_default=0 logo.nologo plymouth.ignore-serial-consoles \
panic=10 memmap=1M\$0x30000000 ramoops.mem_address=0x30000000 ramoops.mem_size=0x100000 \
ramoops.record_size=0x20000 ramoops.console_size=0x40000 ramoops.ecc=1 \
console=tty1 console=ttyS0,115200" | tr -s ' ' > /boot/cmdline.txt
cat /boot/cmdline.txt
