#!/bin/sh
# The phone's languages are generated, and the person at the phone can set
# the system language (through Settings' helper).
. "$(dirname "$0")/lib.sh"
fail=0
check() { if eval "$2"; then echo "ok: $1"; else echo "not ok: $1"; fail=1; fi; }
for l in en_GB en_US de_DE es_ES fr_FR it_IT nl_NL pl_PL pt_PT pt_BR sv_SE; do
    check "$l generated" "locale -a | grep -qix '$l.utf8'"
done
# Debian's systemd refuses localed's SetLocale (systemd-localed-read-only
# .conf), so Settings sets the phone's language through its helper.
H=/usr/libexec/wild-settings/wild-settings-helper
saved=$(cat /etc/default/locale 2>/dev/null || true)
check "the helper sets LANG=de_DE.UTF-8" "$H locale de_DE.UTF-8 en_GB.UTF-8"
check "/etc/default/locale has it" "grep -q '^LANG=de_DE.UTF-8' /etc/default/locale"
check "formats follow separately" "grep -q '^LC_TIME=en_GB.UTF-8' /etc/default/locale"
check "a locale that is not generated is refused" "! $H locale xx_XX.UTF-8 2>/dev/null"
printf '%s
' "$saved" > /etc/default/locale
[ "$fail" = 0 ] && echo "PASS languages" && exit 0
echo "FAIL languages"
exit 1
