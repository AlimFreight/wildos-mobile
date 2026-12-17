/*
 * Plays short force-feedback pulses the way feedbackd does (FF_RUMBLE with
 * a replay length), to check a phone's vibra device without a session.
 *
 *   ff-pulse /dev/input/eventN [ms ...]     default: 8 15 30 300
 *
 * Under 50 ms the cs40l2x driver plays the stock click wave whatever the
 * length; from 50 ms on it runs the long buzz for that time.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BITS_PER_LONG (8 * sizeof(long))
#define TEST(bit, arr) ((arr[(bit) / BITS_PER_LONG] >> ((bit) % BITS_PER_LONG)) & 1)

static int pulse(int fd, int ms)
{
	struct ff_effect e = {
		.type = FF_RUMBLE,
		.id = -1,
		.u.rumble.strong_magnitude = 0xc000,
		.replay.length = ms,
	};
	struct input_event ev = { .type = EV_FF };

	if (ioctl(fd, EVIOCSFF, &e) < 0) {
		fprintf(stderr, "upload %d ms: %s\n", ms, strerror(errno));
		return -1;
	}
	ev.code = e.id;
	ev.value = 1;
	if (write(fd, &ev, sizeof(ev)) != sizeof(ev)) {
		fprintf(stderr, "play %d ms: %s\n", ms, strerror(errno));
		return -1;
	}
	printf("pulse %d ms\n", ms);
	fflush(stdout);
	/* The driver stops long effects itself; the gap keeps pulses apart. */
	usleep((ms + 700) * 1000);
	ioctl(fd, EVIOCRMFF, e.id);
	return 0;
}

int main(int argc, char **argv)
{
	unsigned long ff[(FF_CNT + BITS_PER_LONG - 1) / BITS_PER_LONG] = { 0 };
	static const int defaults[] = { 8, 15, 30, 300 };
	char name[64] = "";
	int fd, n = 0, i;

	if (argc < 2) {
		fprintf(stderr, "usage: %s /dev/input/eventN [ms ...]\n", argv[0]);
		return 2;
	}
	fd = open(argv[1], O_RDWR);
	if (fd < 0) {
		perror(argv[1]);
		return 1;
	}
	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ff)), ff) < 0)
		perror("EVIOCGBIT");
	ioctl(fd, EVIOCGEFFECTS, &n);
	printf("%s: rumble %d periodic %d custom %d, %d effects\n", name,
	       (int)TEST(FF_RUMBLE, ff), (int)TEST(FF_PERIODIC, ff),
	       (int)TEST(FF_CUSTOM, ff), n);
	if (!TEST(FF_RUMBLE, ff)) {
		fprintf(stderr, "no FF_RUMBLE on this device\n");
		return 1;
	}
	if (argc > 2) {
		for (i = 2; i < argc; i++)
			if (pulse(fd, atoi(argv[i])))
				return 1;
	} else {
		for (i = 0; i < (int)(sizeof(defaults) / sizeof(defaults[0])); i++)
			if (pulse(fd, defaults[i]))
				return 1;
	}
	return 0;
}
