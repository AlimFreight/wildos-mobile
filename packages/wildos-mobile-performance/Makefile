CFLAGS ?= -O2 -g
CFLAGS += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -D_GNU_SOURCE
PKG_CONFIG ?= pkg-config
LIBS = $(shell $(PKG_CONFIG) --libs libsystemd)
SRC = src/perfd.c src/apps.c src/boost.c src/memory.c src/preload.c src/thermal.c

wildos-perfd: $(SRC) src/perfd.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) $(LIBS)

clean:
	rm -f wildos-perfd

.PHONY: clean
