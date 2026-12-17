# Threat model

This page grows into the plain threat-model page the spec asks for (ships at
M8). Until then it records the honest current state.

## Current state (M2)

The base is hardened: Kicksecure security-misc, AppArmor, hardened_malloc
in network-facing services, a default-deny firewall, USB data blocked while
locked, a private Wi-Fi address per network, no background pings, and the
root filesystem encrypted with LUKS2 and argon2id. Development images:

- use PIN `123456` for the disk and for user `wild`
- encrypt the disk, but with a PIN everyone knows
- have a serial console for automated boot tests

They are for QEMU only. Do not put personal data in them.

## What Wild OS Mobile will and will not protect against

Most Linux-capable phones cannot relock their bootloader with custom keys, so
there is no verified boot. Someone with physical access and an unlocked
bootloader could tamper with the phone below the OS. Wild OS Mobile is
hardened and private; it is not equal to GrapheneOS and is never described as
such.

The full page, covering encryption, USB, network, app sandboxing and duress
PIN, is written alongside M2 and M3 as each protection lands.
