#!/bin/sh
set -e

user="$1"
password="$2"
if [ -z "$user" ] || [ -z "$password" ]; then
    echo "usage: setup-user.sh USER PASSWORD" >&2
    exit 1
fi

adduser --gecos "$user" --disabled-password --shell /bin/bash "$user"
# No sudo, adm or input: the phone has no administrator, and input would let
# any unsandboxed process read every touch and key (Phoc gets the devices
# through logind). Development images add sudo in their device recipe.
for group in plugdev bluetooth feedbackd video render; do
    if getent group "$group" >/dev/null; then
        adduser "$user" "$group"
    fi
done
echo "${user}:${password}" | chpasswd
