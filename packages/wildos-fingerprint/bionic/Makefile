# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Derek Ross and Omamobile contributors (fingerprint/Makefile)
# Copyright (c) 2026 Wild OS contributors
#
# The fingerprint sandbox's bionic (aarch64) programs:
#
#   OUT/wildos-fp-shim.so    the preload shim (every Android process), Pixel 6
#   OUT/wildos-fp-bridge     the HAL client that fprintd's driver talks to
#   OUT/fajita-fp-shim.so    the same shim for the OnePlus 6T's Android 11
#   OUT/fajita-fp-bridge     the OnePlus 6T's bridge
#
#   make NDK=<android-ndk-r27c>              no Google files needed
#   make NDK=<android-ndk-r27c> CHROOT=...   link against the extracted image
#
# By default both link against the NDK's bionic stubs, and the bridge against
# stubs/libbinder_ndk.c, so the package builds anywhere. With CHROOT (the
# root/ that tools/extract-fingerprint-vendor writes) they link against the
# phone's own libc and libbinder_ndk instead, as Omamobile builds them; the
# output is the same program, and that build proves every symbol the bridge
# needs is really exported by the phone's libraries. At run time the bionic
# linker loads the phone's libraries either way.

API      ?= 35
OUT      ?= out
CFLAGS   ?= -O2
WARN     := -Wall -Wextra -Werror
SHIM_SRC := shim/omamobile-fp-shim.c
BRIDGE_SRC := bridge/omamobile-fp-bridge.c

ifndef NDK
$(error set NDK=<android-ndk r27 or later>)
endif
TOOLCHAIN := $(NDK)/toolchains/llvm/prebuilt/linux-x86_64
CC       := $(TOOLCHAIN)/bin/aarch64-linux-android$(API)-clang
SYSROOT_LIB := $(TOOLCHAIN)/sysroot/usr/lib/aarch64-linux-android/$(API)

ifdef CHROOT
LIBC     := $(CHROOT)/apex/com.android.runtime/lib64/bionic/libc.so
LIBDL    := $(CHROOT)/apex/com.android.runtime/lib64/bionic/libdl.so
LIBBINDER_NDK := $(CHROOT)/system/lib64/libbinder_ndk.so
else
LIBC     := $(SYSROOT_LIB)/libc.so
LIBDL    := $(SYSROOT_LIB)/libdl.so
LIBBINDER_NDK := $(OUT)/stubs/libbinder_ndk.so
endif

all: $(OUT)/wildos-fp-shim.so $(OUT)/wildos-fp-bridge fajita

$(OUT)/wildos-fp-shim.so: $(SHIM_SRC)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(WARN) -fPIC -fvisibility=hidden -shared -nostdlib \
		-Wl,--no-undefined -Wl,-soname,wildos-fp-shim.so -o $@ $< \
		$(LIBC) $(LIBDL)

$(OUT)/stubs/libbinder_ndk.so: stubs/libbinder_ndk.c stubs/libbinder_ndk.map
	@mkdir -p $(OUT)/stubs
	$(CC) $(WARN) -fPIC -shared -nostdlib -Wl,-soname,libbinder_ndk.so \
		-Wl,--version-script=stubs/libbinder_ndk.map -o $@ $<

# No crtbegin: the bridge has its own _start (see its header).
$(OUT)/wildos-fp-bridge: $(BRIDGE_SRC) $(LIBBINDER_NDK)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(WARN) -fPIE -pie -nostdlib -fno-stack-protector \
		-Wl,--dynamic-linker=/system/bin/linker64 -Wl,-z,now \
		-Wl,-z,relro -Wl,--hash-style=gnu -Wl,--no-undefined \
		-Wl,--allow-shlib-undefined \
		-o $@ $< $(LIBBINDER_NDK) $(LIBC)

# The 6T's runtime is Android 11, so its programs are built for API 30
# whatever API the Pixel's use: a shim built for 35 asks the 6T's bionic for
# symbols it does not have. The bridge loads OnePlus's HAL module with dlopen
# and needs nothing but libc and libdl. Always against the NDK's stubs: the
# 6T's tree has no libbinder_ndk to check against.
FAJITA_API := 30
FAJITA_SRC := bridge/fajita-fp-bridge.c
FAJITA_CC  := $(TOOLCHAIN)/bin/aarch64-linux-android$(FAJITA_API)-clang
FAJITA_LIB := $(TOOLCHAIN)/sysroot/usr/lib/aarch64-linux-android/$(FAJITA_API)

fajita: $(OUT)/fajita-fp-shim.so $(OUT)/fajita-fp-bridge

$(OUT)/fajita-fp-shim.so: $(SHIM_SRC)
	@mkdir -p $(OUT)
	$(FAJITA_CC) $(CFLAGS) $(WARN) -fPIC -fvisibility=hidden -shared -nostdlib \
		-Wl,--no-undefined -Wl,-soname,fajita-fp-shim.so -o $@ $< \
		$(FAJITA_LIB)/libc.so $(FAJITA_LIB)/libdl.so

# No crtbegin: the bridge has its own _start (see its header).
$(OUT)/fajita-fp-bridge: $(FAJITA_SRC)
	@mkdir -p $(OUT)
	$(FAJITA_CC) $(CFLAGS) $(WARN) -fPIE -pie -nostdlib -fno-stack-protector \
		-Wl,--dynamic-linker=/system/bin/linker64 -Wl,-z,now \
		-Wl,-z,relro -Wl,--hash-style=gnu -Wl,--no-undefined \
		-o $@ $< $(FAJITA_LIB)/libdl.so $(FAJITA_LIB)/libc.so

clean:
	rm -rf $(OUT)

.PHONY: all fajita clean
