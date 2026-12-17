# x86_64 preview (qemu-x86)

The same Wild OS image built for x86_64, so it runs in QEMU with KVM at close
to native speed on a PC. For looking at and trying the interface; the phone
target is arm64 (`qemu-virt`, then the OnePlus 6T). See docs/decisions.md,
D31.

Screen: 440 x 956 at scale 1. Build and run:

    tools/build.sh -d qemu-x86 packages
    tools/build.sh -d qemu-x86 image
    tools/build.sh -d qemu-x86 run
