# SPDX-License-Identifier: Apache-2.0
CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Wno-address-of-packed-member

wild-cbd: wild-cbd.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $<

clean:
	rm -f wild-cbd

.PHONY: clean
