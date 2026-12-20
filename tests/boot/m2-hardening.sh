#!/bin/sh
# shellcheck disable=SC2016  # the sh -c strings expand inside the guest, on purpose
# M2: every hardening default is in force on a booted image.

check() {
    name="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS $name"; else echo "FAIL $name"; fi
}

# Storage: root is LUKS2 with argon2id.
root_src="$(findmnt -no SOURCE /)"
backing="$(cryptsetup status "$root_src" 2>/dev/null | awk '/device:/ {print $2}')"
check "root is on dm-crypt" test -n "$backing"
check "root is LUKS2" sh -c "cryptsetup luksDump '$backing' | grep -q '^Version:[[:space:]]*2'"
check "LUKS key slot uses argon2id" sh -c "cryptsetup luksDump '$backing' | grep -q 'PBKDF:[[:space:]]*argon2id'"

# Kicksecure security-misc.
check "security-misc installed" dpkg-query -W -f='${Status}' security-misc-shared
check "kernel pointers hidden (kptr_restrict=2)" sh -c '[ "$(sysctl -n kernel.kptr_restrict)" = 2 ]'
check "dmesg restricted" sh -c '[ "$(sysctl -n kernel.dmesg_restrict)" = 1 ]'
check "ptrace restricted (yama >= 2)" sh -c '[ "$(sysctl -n kernel.yama.ptrace_scope)" -ge 2 ]'
check "hardened boot parameters active" grep -q 'init_on_free=1' /proc/cmdline

# AppArmor.
check "AppArmor enabled" sh -c 'aa-enabled | grep -q Yes'

# hardened_malloc in network-facing services.
check "hardened_malloc library installed" test -f /usr/lib/hardened_malloc/libhardened_malloc.so
for svc in NetworkManager ModemManager wpa_supplicant bluetooth usbguard upower accounts-daemon; do
    if [ -z "$(systemctl list-unit-files --no-legend "$svc.service" 2>/dev/null)" ]; then
        echo "SKIP hardened_malloc for $svc (not installed in this image)"
        continue
    fi
    pid="$(systemctl show -p MainPID --value "$svc" 2>/dev/null)"
    if [ -n "$pid" ] && [ "$pid" != 0 ]; then
        check "hardened_malloc loaded in $svc" grep -q libhardened_malloc "/proc/$pid/maps"
    else
        # Not running in this VM (no modem, Wi-Fi or Bluetooth hardware).
        check "hardened_malloc set for $svc (not running here)" \
            sh -c "systemctl show -p Environment --value $svc | grep -q libhardened_malloc"
    fi
done

# Firewall.
check "firewall service active" systemctl is-active --quiet wildos-firewall
check "inbound policy is drop" sh -c "nft list chain inet wildos input | grep -q 'policy drop'"

# USB.
check "USBGuard running" systemctl is-active --quiet usbguard
check "USB lock follower running" systemctl is-active --quiet wildos-usb-lock
check "new USB devices blocked while locked" sh -c '[ "$(usbguard get-parameter ImplicitPolicyTarget)" = block ]'

# Network privacy.
check "private Wi-Fi address per network" sh -c "NetworkManager --print-config | grep -q 'wifi.cloned-mac-address=stable-ssid'"
check "randomised Wi-Fi scanning" sh -c "NetworkManager --print-config | grep -q 'wifi.scan-rand-mac-address=yes'"
check "connectivity check off" sh -c "NetworkManager --print-config | sed -n '/^\[connectivity\]/,/^\[/p' | grep -q 'enabled=false'"

# No telemetry.
check "popularity-contest absent" sh -c '! dpkg-query -W -f="\${Status}" popularity-contest 2>/dev/null | grep -q "install ok installed"'
check "fwupd refresh timer masked" sh -c '[ "$(systemctl is-enabled fwupd-refresh.timer 2>&1)" = masked ] || ! systemctl cat fwupd-refresh.timer >/dev/null 2>&1'
check "geoclue network lookups off" grep -rqs '^enable=false' /etc/geoclue/conf.d/90-wildos.conf
check "location services off by default" sh -c "XDG_RUNTIME_DIR=/tmp gsettings get org.gnome.system.location enabled | grep -q false"

exit 0
