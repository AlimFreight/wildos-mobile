#!/usr/bin/env bash
# shellcheck disable=SC2054  # QEMU options use commas inside one argument
# Boots a development image. Runs inside the build container (tools/build.sh run).
#   --arch arm64  the phone's architecture, emulated on an x86 PC (slow)
#   --arch amd64  the x86 preview build, run with KVM at close to native speed
set -euo pipefail

image=""
headless=0
persist=0
serial=""
qmp=""
dev_pin=""
arch=arm64
screen=720x1560
monitor_extra=()

usage() {
    cat <<'EOF'
Usage: tools/run-qemu.sh --image FILE [--arch arm64|amd64] [--headless] [--persist] [--dev-pin PIN]
                         [--serial CHARDEV] [--qmp SOCKET] [-- extra qemu args]
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --image) image="$2"; shift 2 ;;
        --headless) headless=1; shift ;;
        --persist) persist=1; shift ;;
        --serial) serial="$2"; shift 2 ;;
        --qmp) qmp="$2"; shift 2 ;;
        --dev-pin) dev_pin="$2"; shift 2 ;;
        --arch) arch="$2"; shift 2 ;;
        --screen) screen="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        --) shift; monitor_extra=("$@"); break ;;
        *) echo "run-qemu.sh: unknown argument '$1'" >&2; usage; exit 1 ;;
    esac
done

[ -f "$image" ] || { echo "run-qemu.sh: image '$image' not found; run tools/build.sh image" >&2; exit 1; }

# Images built for direct boot have their kernel, initramfs and command line
# next to them; older images boot through UEFI firmware and GRUB.
base="${image%.img}"
boot=()
if [ -f "$base.vmlinuz" ] && [ -f "$base.initrd" ] && [ -f "$base.cmdline" ]; then
    boot=(-kernel "$base.vmlinuz" -initrd "$base.initrd" -append "$(cat "$base.cmdline")")
else
    vars="$(mktemp --suffix=.fd)"
    trap 'rm -f "$vars"' EXIT
    cp /usr/share/AAVMF/AAVMF_VARS.fd "$vars"
    boot=(-drive "if=pflash,format=raw,readonly=on,file=/usr/share/AAVMF/AAVMF_CODE.fd"
          -drive "if=pflash,format=raw,file=$vars")
fi

# The screen size comes from the device (DEVICE_SCREEN in device.conf).
# edid=off stops QEMU's window from telling the guest its own size, which
# would otherwise change the phone's screen whenever the window changes.
if [ "$arch" = amd64 ]; then
    qemu=qemu-system-x86_64
    machine=(-machine q35 -smp 8 -m "${WILDOS_EMU_MEM:-4G}")
    if [ -e /dev/kvm ]; then
        machine+=(-accel kvm -cpu host)
    else
        machine+=(-accel tcg)
    fi
    gpu=(-device "virtio-vga,xres=${screen%x*},yres=${screen#*x},edid=off")
else
    qemu=qemu-system-aarch64
    # x86 hosts emulate aarch64 with TCG; an aarch64 host with KVM runs it natively.
    machine=(-machine virt -smp 4 -m 4G -accel tcg,thread=multi -cpu max,pauth-impdef=on)
    if [ "$(uname -m)" = aarch64 ] && [ -e /dev/kvm ]; then
        machine=(-machine virt -smp 4 -m 4G -accel kvm -cpu host)
    fi
    gpu=(-device "virtio-gpu-pci,xres=${screen%x*},yres=${screen#*x},edid=off")
fi

args=(
    "${machine[@]}"
    "${boot[@]}"
    -drive "if=none,id=disk,format=raw,file=$image"
    -device virtio-blk-pci,drive=disk
    "${gpu[@]}"
    -device virtio-tablet-pci
    -device virtio-keyboard-pci
    # A USB controller with nothing plugged in, as on a phone: USBGuard only
    # runs where there is a USB bus.
    -device qemu-xhci
    -netdev user,id=net0
    -device virtio-net-pci,netdev=net0
    -device virtio-rng-pci
)

[ "$persist" = 1 ] || args+=(-snapshot)

if [ "$headless" = 1 ]; then
    # Not -display none: with no display, QEMU never refreshes the screen,
    # the virtual GPU's page flips barely complete, and the compositor sends
    # apps a few frame callbacks a minute, so every animation stalls. SDL's
    # off-screen driver refreshes like a real window without showing one.
    export SDL_VIDEODRIVER=offscreen
    args+=(-display sdl)
else
    # One pixel for one pixel, so the window keeps the phone's exact shape.
    args+=(-display gtk,zoom-to-fit=off)
fi

if [ -n "$serial" ]; then
    args+=(-serial "$serial")
elif [ "$headless" = 1 ]; then
    args+=(-serial mon:stdio)
else
    args+=(-serial null)
fi

[ -n "$qmp" ] && args+=(-qmp "unix:$qmp,server=on,wait=off")
# Development images read their disk PIN from here (see qemu-keyscript).
[ -n "$dev_pin" ] && args+=(-fw_cfg "name=opt/org.wildos.dev-pin,string=$dev_pin")

exec "$qemu" "${args[@]}" "${monitor_extra[@]}"
