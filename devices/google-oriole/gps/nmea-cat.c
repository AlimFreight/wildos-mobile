// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * nmea-cat: reads an NMEA unix socket (bcm4776-gnssd's, or geoclue's
 * source socket) for a while and copies it to stdout. On stderr it reports
 * when the first satellites and the first fix arrived, so a probe run gives
 * a time to first fix without needing socat or gpsd on the phone.
 *
 *   nmea-cat SOCKET SECONDS > nmea.log
 *
 * Connecting is what starts the chip: bcm4776-gnssd powers the receiver
 * only while a client is connected, so the clock starts at connect().
 */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* field n (0 = sentence id) of a comma separated sentence, or "" */
static const char *field(const char *s, int n, char *buf, size_t len)
{
	while (n-- > 0) {
		s = strchr(s, ',');
		if (!s)
			return "";
		s++;
	}
	size_t i = 0;
	while (s[i] && s[i] != ',' && s[i] != '*' && i + 1 < len) {
		buf[i] = s[i];
		i++;
	}
	buf[i] = 0;
	return buf;
}

int main(int argc, char **argv)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	char line[512], f[32];
	size_t used = 0;
	double t0, first_gsv = -1, first_fix = -1;
	int fd, secs, maxsat = 0, fixes = 0;

	if (argc != 3) {
		fprintf(stderr, "usage: %s SOCKET SECONDS\n", argv[0]);
		return 2;
	}
	secs = atoi(argv[2]);
	if (strlen(argv[1]) >= sizeof(sa.sun_path))
		return 2;
	strcpy(sa.sun_path, argv[1]);
	fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0 || connect(fd, (struct sockaddr *)&sa, sizeof(sa))) {
		fprintf(stderr, "%s: %s\n", argv[1], strerror(errno));
		return 1;
	}
	t0 = now();
	while (now() - t0 < secs) {
		struct pollfd p = { fd, POLLIN, 0 };
		int ms = (int)((secs - (now() - t0)) * 1000);

		if (poll(&p, 1, ms > 0 ? ms : 0) <= 0)
			continue;
		ssize_t n = read(fd, line + used, sizeof(line) - 1 - used);
		if (n <= 0) {
			fprintf(stderr, "socket closed after %.1f s\n", now() - t0);
			break;
		}
		fwrite(line + used, 1, n, stdout);
		used += n;
		line[used] = 0;

		/* summarise whole lines only; a partial one waits for the next read */
		char *s = line, *e;
		while ((e = strchr(s, '\n'))) {
			*e = 0;
			if (strlen(s) > 6 && !strncmp(s + 3, "GSV", 3)) {
				int inview = atoi(field(s, 3, f, sizeof(f)));
				if (first_gsv < 0 && inview > 0) {
					first_gsv = now() - t0;
					fprintf(stderr, "satellites in view after %.1f s\n", first_gsv);
				}
				if (inview > maxsat)
					maxsat = inview;
			} else if (strlen(s) > 6 && !strncmp(s + 3, "GGA", 3) &&
				   atoi(field(s, 6, f, sizeof(f))) > 0) {
				fixes++;
				if (first_fix < 0) {
					first_fix = now() - t0;
					fprintf(stderr, "first fix after %.1f s\n", first_fix);
				}
			}
			s = e + 1;
		}
		used = strlen(s);
		memmove(line, s, used);
		if (used >= sizeof(line) - 1)
			used = 0;
	}
	fflush(stdout);
	fprintf(stderr, "summary: %d s, first satellites %.1f s, first fix %.1f s, "
		"%d fixes, at most %d satellites in one GSV group\n",
		secs, first_gsv, first_fix, fixes, maxsat);
	return first_fix < 0 ? 3 : 0;
}
