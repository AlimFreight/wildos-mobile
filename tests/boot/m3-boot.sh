#!/bin/sh
# M3: the Wild OS start-up animation and unlock screen are what boots.

check() {
    name="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS $name"; else echo "FAIL $name"; fi
}

check "Plymouth theme is wildos" sh -c "plymouth-set-default-theme | grep -qx wildos"
check "theme frames installed" test -f /usr/share/plymouth/themes/wildos/720/trace-000.png
check "kernel booted quiet with splash" sh -c "grep -q ' quiet splash ' /proc/cmdline"
check "no cursor on the console" grep -q "vt.global_cursor_default=0" /proc/cmdline
check "serial is the system console" sh -c "tail -c 40 /proc/cmdline | grep -q ttyAMA0"
check "disk unlocks through wild-unlock" grep -q "wild-unlock" /etc/crypttab
check "wild-unlock is in the initramfs" sh -c "lsinitramfs /boot/initrd.img-* | grep -q usr/libexec/wild-unlock/wild-unlock"
check "Wild OS theme is in the initramfs" sh -c "lsinitramfs /boot/initrd.img-* | grep -q plymouth/themes/wildos/wildos.script"
exit 0
