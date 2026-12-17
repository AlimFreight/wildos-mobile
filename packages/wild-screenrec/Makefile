CFLAGS ?= -O2 -g
CFLAGS += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE
PKG_CONFIG ?= pkg-config
WAYLAND_SCANNER ?= wayland-scanner
PKGS = wayland-client gbm egl glesv2 libdrm libavcodec libavformat libavutil
DMABUF_XML = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)/unstable/linux-dmabuf/linux-dmabuf-unstable-v1.xml
GEN = linux-dmabuf-v1-client-protocol.h linux-dmabuf-v1-protocol.c \
      wlr-screencopy-unstable-v1-client-protocol.h wlr-screencopy-unstable-v1-protocol.c

wild-screenrec: src/screenrec.c $(GEN)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I. $(shell $(PKG_CONFIG) --cflags $(PKGS)) $(LDFLAGS) -o $@ \
		src/screenrec.c linux-dmabuf-v1-protocol.c wlr-screencopy-unstable-v1-protocol.c \
		$(shell $(PKG_CONFIG) --libs $(PKGS))

linux-dmabuf-v1-client-protocol.h: $(DMABUF_XML)
	$(WAYLAND_SCANNER) client-header $< $@
linux-dmabuf-v1-protocol.c: $(DMABUF_XML)
	$(WAYLAND_SCANNER) private-code $< $@
wlr-screencopy-unstable-v1-client-protocol.h: protocols/wlr-screencopy-unstable-v1.xml
	$(WAYLAND_SCANNER) client-header $< $@
wlr-screencopy-unstable-v1-protocol.c: protocols/wlr-screencopy-unstable-v1.xml
	$(WAYLAND_SCANNER) private-code $< $@

install: wild-screenrec
	install -D -m 0755 wild-screenrec $(DESTDIR)/usr/bin/wild-screenrec

clean:
	rm -f wild-screenrec $(GEN)

.PHONY: install clean
