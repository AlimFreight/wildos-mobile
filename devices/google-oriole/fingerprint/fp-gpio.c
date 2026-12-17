/*
 * Drives the Goodix sensor's reset and watches its interrupt line from
 * userspace, the two jobs the stock goodixfp driver does for the HAL
 * (gf_hw_reset and the IRQ it forwards over netlink).
 *
 *   fp-gpio reset [hold-ms]   pulse reset low for 3 ms, then wait hold-ms
 *                             (default 60) with it high, as gf_hw_reset does
 *   fp-gpio set <0|1>         drive the reset line raw low or high
 *   fp-gpio irq [seconds]     print interrupt edges (default 10 s)
 *
 * Lines from the stock device tree: reset gpp4-3 (active low), IRQ gpa9-2.
 * Uses the GPIO v2 character device ABI, so no libgpiod is needed.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* linux/gpio.h (v2), copied so the static build has no header dependency. */
struct gpiochip_info {
	char name[32];
	char label[32];
	uint32_t lines;
};

#define GPIO_V2_LINES_MAX 64
#define GPIO_V2_LINE_NUM_ATTRS_MAX 10

struct gpio_v2_line_attribute {
	uint32_t id;
	uint32_t padding;
	uint64_t values;
};

struct gpio_v2_line_config_attribute {
	struct gpio_v2_line_attribute attr;
	uint64_t mask;
};

struct gpio_v2_line_config {
	uint64_t flags;
	uint32_t num_attrs;
	uint32_t padding[5];
	struct gpio_v2_line_config_attribute attrs[GPIO_V2_LINE_NUM_ATTRS_MAX];
};

struct gpio_v2_line_request {
	uint32_t offsets[GPIO_V2_LINES_MAX];
	char consumer[32];
	struct gpio_v2_line_config config;
	uint32_t num_lines;
	uint32_t event_buffer_size;
	uint32_t padding[5];
	int32_t fd;
};

struct gpio_v2_line_values {
	uint64_t bits;
	uint64_t mask;
};

struct gpio_v2_line_event {
	uint64_t timestamp_ns;
	uint32_t id;
	uint32_t offset;
	uint32_t seqno;
	uint32_t line_seqno;
	uint32_t padding[6];
};

#define GPIO_V2_LINE_FLAG_INPUT (1ULL << 2)
#define GPIO_V2_LINE_FLAG_OUTPUT (1ULL << 3)
#define GPIO_V2_LINE_FLAG_EDGE_RISING (1ULL << 4)
#define GPIO_V2_LINE_FLAG_EDGE_FALLING (1ULL << 5)
#define GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES 2

#define GPIO_GET_CHIPINFO_IOCTL _IOR(0xB4, 0x01, struct gpiochip_info)
#define GPIO_V2_GET_LINE_IOCTL _IOWR(0xB4, 0x07, struct gpio_v2_line_request)
#define GPIO_V2_LINE_SET_VALUES_IOCTL _IOWR(0xB4, 0x0F, struct gpio_v2_line_values)
#define GPIO_V2_LINE_GET_VALUES_IOCTL _IOWR(0xB4, 0x0E, struct gpio_v2_line_values)

#define RESET_BANK "gpp4"
#define RESET_LINE 3
#define IRQ_BANK "gpa9"
#define IRQ_LINE 2

/* Bank labels are unique on gs101, chip numbers are not stable across boots. */
static int open_bank(const char *label)
{
	DIR *d = opendir("/dev");
	struct dirent *e;
	char path[300];

	if (!d)
		return -1;
	while ((e = readdir(d))) {
		struct gpiochip_info info;
		int fd;

		if (strncmp(e->d_name, "gpiochip", 8))
			continue;
		snprintf(path, sizeof(path), "/dev/%s", e->d_name);
		fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0)
			continue;
		if (!ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info) && !strcmp(info.label, label)) {
			closedir(d);
			return fd;
		}
		close(fd);
	}
	closedir(d);
	fprintf(stderr, "no gpiochip labelled %s\n", label);
	return -1;
}

static int request_line(const char *bank, unsigned line, uint64_t flags, int value)
{
	struct gpio_v2_line_request req;
	int chip = open_bank(bank);

	if (chip < 0)
		return -1;
	memset(&req, 0, sizeof(req));
	req.offsets[0] = line;
	req.num_lines = 1;
	snprintf(req.consumer, sizeof(req.consumer), "fp-gpio");
	req.config.flags = flags;
	if (flags & GPIO_V2_LINE_FLAG_OUTPUT) {
		req.config.num_attrs = 1;
		req.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
		req.config.attrs[0].attr.values = value ? 1 : 0;
		req.config.attrs[0].mask = 1;
	}
	if (ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &req) < 0) {
		fprintf(stderr, "request %s-%u: %s\n", bank, line, strerror(errno));
		close(chip);
		return -1;
	}
	close(chip);
	return req.fd;
}

static int set_value(int fd, int v)
{
	struct gpio_v2_line_values vals = { .bits = v ? 1 : 0, .mask = 1 };

	return ioctl(fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &vals);
}

static void sleep_ms(unsigned ms)
{
	struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000 };

	while (nanosleep(&ts, &ts) && errno == EINTR)
		;
}

int main(int argc, char **argv)
{
	int fd;

	if (argc >= 2 && !strcmp(argv[1], "reset")) {
		unsigned hold = argc > 2 ? (unsigned)atoi(argv[2]) : 60;

		/*
		 * Requesting the line as output high first means a sensor that
		 * is already out of reset only sees the one intended pulse.
		 */
		fd = request_line(RESET_BANK, RESET_LINE, GPIO_V2_LINE_FLAG_OUTPUT, 1);
		if (fd < 0)
			return 1;
		set_value(fd, 0);
		sleep_ms(3);
		set_value(fd, 1);
		sleep_ms(hold);
		/* Samsung pinctrl keeps the pin driven high after release. */
		close(fd);
		printf("reset pulsed\n");
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "set")) {
		fd = request_line(RESET_BANK, RESET_LINE, GPIO_V2_LINE_FLAG_OUTPUT, atoi(argv[2]));
		if (fd < 0)
			return 1;
		close(fd);
		return 0;
	}
	if (argc >= 2 && !strcmp(argv[1], "irq")) {
		int secs = argc > 2 ? atoi(argv[2]) : 10;
		struct gpio_v2_line_values vals = { .mask = 1 };
		struct timespec start, now;
		int n = 0;

		fd = request_line(IRQ_BANK, IRQ_LINE,
				  GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_EDGE_RISING |
					  GPIO_V2_LINE_FLAG_EDGE_FALLING, 0);
		if (fd < 0)
			return 1;
		ioctl(fd, GPIO_V2_LINE_GET_VALUES_IOCTL, &vals);
		printf("irq line level %d\n", (int)(vals.bits & 1));
		fflush(stdout);
		clock_gettime(CLOCK_MONOTONIC, &start);
		for (;;) {
			struct pollfd p = { .fd = fd, .events = POLLIN };
			struct gpio_v2_line_event ev;
			int left;

			clock_gettime(CLOCK_MONOTONIC, &now);
			left = secs * 1000 - (int)((now.tv_sec - start.tv_sec) * 1000 +
						   (now.tv_nsec - start.tv_nsec) / 1000000);
			if (left <= 0)
				break;
			if (poll(&p, 1, left) <= 0)
				continue;
			if (read(fd, &ev, sizeof(ev)) == sizeof(ev)) {
				printf("%llu.%06llu %s\n",
				       (unsigned long long)(ev.timestamp_ns / 1000000000),
				       (unsigned long long)(ev.timestamp_ns / 1000 % 1000000),
				       ev.id == 1 ? "rising" : "falling");
				fflush(stdout);
				n++;
			}
		}
		printf("%d edges\n", n);
		return 0;
	}
	fprintf(stderr, "usage: fp-gpio reset [hold-ms] | set <0|1> | irq [seconds]\n");
	return 2;
}
