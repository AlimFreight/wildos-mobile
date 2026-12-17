// SPDX-License-Identifier: Apache-2.0
/* Stands in for cpif's ioctls so wild-cbd can be run against fake-cp.py. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <sys/ioctl.h>

int ioctl(int fd, unsigned long req, ...)
{
	(void)fd;
	fprintf(stderr, "ioctl 0x%lx\n", req);
	/* IOCTL_GET_CP_STATUS: online */
	return req == _IO('o', 0x27) ? 4 : 0;
}
