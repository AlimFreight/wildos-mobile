#!/usr/bin/env bash
# Builds the QEMU image and boots it. Needs KVM on the runner for debos.
set -euo pipefail
cd "$(dirname "$0")/../.."
tools/build.sh -d qemu-virt image
tools/build.sh -d qemu-virt test-boot
