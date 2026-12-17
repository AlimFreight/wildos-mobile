// SPDX-License-Identifier: Apache-2.0
/*
 * wild-cbd: boots the Pixel 6's Samsung Shannon 5123 modem (CP) through the
 * cpif driver's /dev/umts_boot0.
 *
 * Copyright (C) 2026 Wild OS
 * Portions follow cpboot_v3, Copyright (C) 2020 Samsung Electronics,
 * Licensed under the Apache License, Version 2.0 (see NOTICE).
 *
 * Sources: the SIT download protocol (stage messages, 16 KiB data frames,
 * CRC check, finalize) is the one Samsung's own cpboot_v3 speaks
 * (hardware/samsung_slsi-linaro/exynos, BootDumpExt + ProtocolSit, Apache
 * 2.0); the ioctls and structures are cpif's (drivers/soc/google/cpif,
 * GPL-2.0, as used by our gs101 kernel); the order of calls is the one the
 * stock firmware's cbd made on this phone (devices/google-oriole/inventory/
 * kernel/dmesg.txt): handover block, SPI boot mode, power on, BOOT over SPI,
 * start the bootloader, the stages, complete the boot, clear the boot log.
 *
 *   wild-cbd [-i MODEM_BIN] [-f NAME=FILE]... [-H HANDOVER_CONF] [-d DEV] boot
 *   wild-cbd [-d DEV] poweroff
 *   wild-cbd [-d DEV] status
 *   wild-cbd [-i MODEM_BIN] [-d DEV] crash-reason
 *   wild-cbd -i MODEM_BIN [-f NAME=FILE]... plan
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

/* cpif's boot device ioctls (modem_prj.h) */
#define IOCTL_MAGIC 'o'

enum cp_boot_mode { CP_BOOT_MODE_NORMAL = 0, CP_BOOT_MODE_DUMP = 1 };

struct boot_mode {
	u32 idx;
};

struct cp_image {
	unsigned long long binary;
	u32 size;
	u32 m_offset;
	u32 b_offset;
	u32 mode;
	u32 len;
} __attribute__((packed));

#define CPID_LEN 15
#define CPSIG_LEN 64

struct t_handover_block_info {
	u32 version;
	u32 project_id;
	u32 revision;
	u32 major_id;
	u32 minor_id;
	u32 modem_sku;
	u32 modem_hw;
	u32 cpinfo0;
	u32 cpinfo1;
	u32 cpinfo2;
	u32 rf_sub;
	u32 rf_config;
	u32 reserved[4];
	char cpid[2][CPID_LEN + 1];
	char cpsig[CPSIG_LEN + 1];
} __attribute__((packed));

#define IOCTL_POWER_ON _IO(IOCTL_MAGIC, 0x19)
#define IOCTL_POWER_OFF _IO(IOCTL_MAGIC, 0x20)
#define IOCTL_POWER_RESET _IOW(IOCTL_MAGIC, 0x21, struct boot_mode)
#define IOCTL_START_CP_BOOTLOADER _IOW(IOCTL_MAGIC, 0x22, struct boot_mode)
#define IOCTL_COMPLETE_NORMAL_BOOTUP _IO(IOCTL_MAGIC, 0x23)
#define IOCTL_GET_CP_STATUS _IO(IOCTL_MAGIC, 0x27)
#define IOCTL_LOAD_CP_IMAGE _IOW(IOCTL_MAGIC, 0x40, struct cp_image)
#define IOCTL_GET_CP_BOOTLOG _IO(IOCTL_MAGIC, 0x47)
#define IOCTL_CLR_CP_BOOTLOG _IO(IOCTL_MAGIC, 0x48)
#define IOCTL_HANDOVER_BLOCK_INFO _IO(IOCTL_MAGIC, 0x57)
#define IOCTL_SET_SPI_BOOT_MODE _IO(IOCTL_MAGIC, 0x58)

static const char *const cp_states[] = {
	"offline", "crash-reset", "crash-exit", "booting", "online",
	"nv-rebuilding", "loader-done", "sim-attach", "sim-detach", "crash-watchdog",
};

/* The SIT boot messages: direction, command, stage, status in 4 bits each */
#define MSG_AP2CP 0xA
#define MSG_CP2AP 0xC
#define MSG_READY 0x0
#define MSG_DOWNLOAD 0x1
#define MSG_UPLOAD 0x2
#define MSG_SECURITY 0x3
#define MSG_FINALIZE 0x4
#define MSG_START 0x0
#define MSG_DATA 0xB
#define MSG_DONE 0xD
#define MSG_PASS 0x0
#define MSG_CRC 0x1
#define MSG_DUMP 0xD
#define MSG(dir, cmd, stage, stat) \
	((u16)(((dir) << 12) | ((cmd) << 8) | ((stage) << 4) | (stat)))

#define FIN_STAGE 0xF
#define MSS (16 * 1024)
#define REPLY_TIMEOUT_MS 30000

/* modem.bin starts with a table of contents of up to 16 entries */
#define MAX_TOC 16
#define TOC_NAME_LEN 12

struct toc_entry {
	char name[TOC_NAME_LEN];
	u32 b_offset; /* where it sits in modem.bin */
	u32 m_offset; /* where the CP loads it */
	u32 size;
	u32 crc;
	u32 count; /* first entry only: how many entries */
} __attribute__((packed));

struct data_frame {
	u16 cmd;
	u16 length; /* the payload plus the 8 bytes below */
	u32 total_size;
	u32 data_offset;
	u8 data[MSS];
} __attribute__((packed));

struct crc_frame {
	u32 cmd;
	u32 crc;
} __attribute__((packed));

#define MAX_FILES 8

struct file_override {
	char name[TOC_NAME_LEN + 1];
	const char *path;
};

static const char *dev_path = "/dev/umts_boot0";
static const char *bin_path = "/run/oriole/modem/images/default/modem.bin";
static const char *handover_path;
static struct file_override overrides[MAX_FILES];
static int n_overrides;
static int dev_fd = -1;

static void say(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	fputs("wild-cbd: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
}

static void die(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	fputs("wild-cbd: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
	exit(1);
}

static void *read_at(int fd, u32 offset, u32 size, const char *what)
{
	u8 *buf = malloc(size ? size : 1);
	u32 done = 0;

	if (!buf)
		die("out of memory for %s (%u bytes)", what, size);
	while (done < size) {
		ssize_t n = pread(fd, buf + done, size - done, (off_t)offset + done);

		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			die("%s: short read at %u of %u", what, done, size);
		done += (u32)n;
	}
	return buf;
}

static const char *override_for(const char *name)
{
	for (int i = 0; i < n_overrides; i++)
		if (!strcmp(overrides[i].name, name))
			return overrides[i].path;
	return NULL;
}

struct image {
	int bin_fd;
	struct toc_entry toc[MAX_TOC];
	int count;
	int boot; /* index of BOOT */
};

static void load_toc(struct image *img)
{
	struct toc_entry *t;

	img->bin_fd = open(bin_path, O_RDONLY | O_CLOEXEC);
	if (img->bin_fd < 0)
		die("%s: %s", bin_path, strerror(errno));
	t = read_at(img->bin_fd, 0, sizeof(img->toc), "the table of contents");
	memcpy(img->toc, t, sizeof(img->toc));
	free(t);
	if (strncmp(img->toc[0].name, "TOC", TOC_NAME_LEN))
		die("%s has no table of contents", bin_path);
	img->count = (int)img->toc[0].count;
	if (img->count < 2 || img->count > MAX_TOC)
		die("%s: %d table entries", bin_path, img->count);
	img->boot = -1;
	for (int i = 0; i < img->count; i++) {
		char name[TOC_NAME_LEN + 1] = { 0 };

		memcpy(name, img->toc[i].name, TOC_NAME_LEN);
		if (!strcmp(name, "BOOT"))
			img->boot = i;
		/* Samsung's table ends at OFFSET: what follows is not loaded */
		if (!strcmp(name, "OFFSET")) {
			img->count = i;
			break;
		}
	}
	if (img->boot < 0)
		die("%s has no BOOT entry", bin_path);
}

static void entry_name(const struct toc_entry *e, char out[TOC_NAME_LEN + 1])
{
	memset(out, 0, TOC_NAME_LEN + 1);
	memcpy(out, e->name, TOC_NAME_LEN);
}

/*
 * The stage number the CP knows each entry by: BOOT is stage 0 and was
 * already sent over SPI, the others count up from 1 in table order.
 */
static int stage_of(const struct image *img, int i)
{
	if (i == img->boot)
		return 0;
	return i < img->boot ? i + 1 : i;
}

/* An entry's bytes: from its own file (NV) or from modem.bin. */
static void *entry_data(const struct image *img, int i)
{
	const struct toc_entry *e = &img->toc[i];
	char name[TOC_NAME_LEN + 1];
	const char *path;
	struct stat st;
	void *buf;
	int fd;

	entry_name(e, name);
	path = override_for(name);
	/* NV comes from the phone's efs, as Samsung's loader takes it */
	if (!path && (!strcmp(name, "NV_NORM") || !strcmp(name, "NV_PROT")))
		die("%s needs its file (-f %s=PATH)", name, name);
	if (!path)
		return read_at(img->bin_fd, e->b_offset, e->size, name);
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		die("%s for %s: %s", path, name, strerror(errno));
	if (fstat(fd, &st) || (u32)st.st_size < e->size)
		die("%s holds %lld bytes, %s needs %u", path, (long long)st.st_size, name, e->size);
	buf = read_at(fd, 0, e->size, path);
	close(fd);
	return buf;
}

static void print_plan(const struct image *img)
{
	for (int i = 0; i < img->count; i++) {
		const struct toc_entry *e = &img->toc[i];
		const char *path;
		char name[TOC_NAME_LEN + 1];

		entry_name(e, name);
		path = override_for(name);
		printf("%-8s stage %-2d b_off 0x%08x m_off 0x%08x size 0x%08x crc 0x%08x%s%s%s\n",
		       name, stage_of(img, i), e->b_offset, e->m_offset, e->size, e->crc,
		       i == img->boot ? " (SPI)" : "", path ? " from " : "", path ? path : "");
	}
}

static int wait_readable(void)
{
	struct pollfd pfd = { .fd = dev_fd, .events = POLLIN };
	int hups = 0;

	for (;;) {
		int r = poll(&pfd, 1, REPLY_TIMEOUT_MS);

		if (r < 0 && errno == EINTR)
			continue;
		if (r < 0)
			return -errno;
		if (r == 0)
			return -ETIMEDOUT;
		if (pfd.revents & POLLIN)
			return 0;
		/* cpif reports HUP while the CP is still coming out of reset */
		if ((pfd.revents & POLLHUP) && !(pfd.revents & POLLERR) && hups++ < 100) {
			usleep(200000);
			continue;
		}
		return -EIO;
	}
}

static void send_all(const void *buf, size_t len, const char *what)
{
	ssize_t n;

	do
		n = write(dev_fd, buf, len);
	while (n < 0 && errno == EINTR);
	if (n < 0)
		die("sending %s: %s", what, strerror(errno));
	if ((size_t)n != len)
		die("sending %s: %zd of %zu bytes", what, n, len);
}

/* Sends REQ (if any) and checks that the CP answers EXP. */
static void exchange(u32 req, u32 exp)
{
	u32 resp = 0;
	ssize_t n;
	int err;

	if (req)
		send_all(&req, sizeof(req), "a request");
	err = wait_readable();
	if (err)
		die("no answer to 0x%04x (expected 0x%04x): %s", req, exp, strerror(-err));
	do
		n = read(dev_fd, &resp, sizeof(resp));
	while (n < 0 && errno == EINTR);
	if (n < 0)
		die("reading the answer to 0x%04x: %s", req, strerror(errno));
	if (resp != exp)
		die("the CP answered 0x%08x to 0x%04x, expected 0x%04x", resp, req, exp);
}

static void send_stage(const struct image *img, int i)
{
	const struct toc_entry *e = &img->toc[i];
	u32 stage = (u32)stage_of(img, i);
	static struct data_frame frame;
	char name[TOC_NAME_LEN + 1];
	u8 *data;
	u32 sent = 0;

	entry_name(e, name);
	exchange(MSG(MSG_AP2CP, MSG_DOWNLOAD, stage, MSG_START),
		 MSG(MSG_CP2AP, MSG_DOWNLOAD, stage, MSG_START));
	/*
	 * Samsung's loader starts a stage with nothing to send (an empty
	 * entry, or the single-file NV of older modems, which SIT modems
	 * replace with NV_NORM and NV_PROT) and moves on without DONE.
	 */
	if (!e->size || (!strcmp(name, "NV") && !override_for(name))) {
		say("%s: nothing to send", name);
		return;
	}
	data = entry_data(img, i);
	while (sent < e->size) {
		u32 len = e->size - sent < MSS ? e->size - sent : MSS;

		frame.cmd = MSG(MSG_AP2CP, MSG_DOWNLOAD, stage, MSG_DATA);
		frame.length = (u16)(len + 8);
		frame.total_size = e->size;
		frame.data_offset = sent;
		memcpy(frame.data, data + sent, len);
		send_all(&frame, offsetof(struct data_frame, data) + len, name);
		exchange(0, MSG(MSG_CP2AP, MSG_DOWNLOAD, stage, MSG_DATA));
		sent += len;
	}
	free(data);
	/* The firmware image is checked against the CRC in the table */
	if (!strcmp(name, "MAIN")) {
		struct crc_frame c = {
			.cmd = MSG(MSG_AP2CP, MSG_SECURITY, stage, MSG_CRC),
			.crc = e->crc,
		};

		send_all(&c, sizeof(c), "the CRC");
		exchange(0, MSG(MSG_CP2AP, MSG_SECURITY, stage, MSG_PASS));
	}
	exchange(MSG(MSG_AP2CP, MSG_DOWNLOAD, stage, MSG_DONE),
		 MSG(MSG_CP2AP, MSG_DOWNLOAD, stage, MSG_DONE));
	say("%s: %u bytes, stage %u done", name, e->size, stage);
}

static int parse_u32(const char *s, u32 *out)
{
	char *end;
	unsigned long v;

	errno = 0;
	v = strtoul(s, &end, 0);
	if (errno || end == s || *end || v > 0xffffffffUL)
		return -1;
	*out = (u32)v;
	return 0;
}

static void read_string_file(const char *path, char *out, size_t max)
{
	char buf[256];
	ssize_t n;
	size_t len;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		die("%s: %s", path, strerror(errno));
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 0)
		die("%s: %s", path, strerror(errno));
	buf[n] = 0;
	len = strcspn(buf, "\r\n");
	buf[len] = 0;
	if (len > max)
		die("%s: %zu characters, at most %zu fit", path, len, max);
	memcpy(out, buf, len + 1);
}

static int dt_u32(const char *name, u32 *out)
{
	char path[128];
	u8 b[4];
	int fd;

	snprintf(path, sizeof(path), "/proc/device-tree/chosen/plat/%s", name);
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	if (read(fd, b, 4) != 4) {
		close(fd);
		return -1;
	}
	close(fd);
	*out = (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3];
	return 0;
}

/*
 * The stock bootloader describes the board in /chosen/plat (what Android's
 * cbd hands over) and the IMEIs in /chosen/config. The firmware looks its
 * RF board up by platform, product, stage, major, minor and SKU, and
 * crashes right after boot without a match (2026-12-10: "no rf_hwid found
 * in mapping table").
 */
static void handover_from_dt(struct t_handover_block_info *h)
{
	static const struct {
		const char *node;
		size_t off;
	} map[] = {
		{ "platform", offsetof(struct t_handover_block_info, project_id) },
		{ "major", offsetof(struct t_handover_block_info, major_id) },
		{ "minor", offsetof(struct t_handover_block_info, minor_id) },
		{ "modem_sku", offsetof(struct t_handover_block_info, modem_sku) },
		{ "modem_hw", offsetof(struct t_handover_block_info, modem_hw) },
		{ "rf_sub", offsetof(struct t_handover_block_info, rf_sub) },
		{ "rfid", offsetof(struct t_handover_block_info, rf_config) },
		{ "product", offsetof(struct t_handover_block_info, reserved) },
		{ "stage", offsetof(struct t_handover_block_info, reserved) + 4 },
	};

	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (dt_u32(map[i].node, (u32 *)((char *)h + map[i].off)))
			die("the device tree has no /chosen/plat/%s", map[i].node);
	if (!access("/proc/device-tree/chosen/config/imei1", R_OK))
		read_string_file("/proc/device-tree/chosen/config/imei1", h->cpid[0], CPID_LEN);
	if (!access("/proc/device-tree/chosen/config/imei2", R_OK))
		read_string_file("/proc/device-tree/chosen/config/imei2", h->cpid[1], CPID_LEN);
}

/*
 * The handover block tells the CP which board it sits on. Lines of
 * key=value; cpid0/cpid1/cpsig take a value, *_file a file to read it from.
 */
static void load_handover(struct t_handover_block_info *h)
{
	static const struct {
		const char *key;
		size_t off;
	} nums[] = {
		{ "version", offsetof(struct t_handover_block_info, version) },
		{ "project_id", offsetof(struct t_handover_block_info, project_id) },
		{ "revision", offsetof(struct t_handover_block_info, revision) },
		{ "major_id", offsetof(struct t_handover_block_info, major_id) },
		{ "minor_id", offsetof(struct t_handover_block_info, minor_id) },
		{ "modem_sku", offsetof(struct t_handover_block_info, modem_sku) },
		{ "modem_hw", offsetof(struct t_handover_block_info, modem_hw) },
		{ "cpinfo0", offsetof(struct t_handover_block_info, cpinfo0) },
		{ "cpinfo1", offsetof(struct t_handover_block_info, cpinfo1) },
		{ "cpinfo2", offsetof(struct t_handover_block_info, cpinfo2) },
		{ "rf_sub", offsetof(struct t_handover_block_info, rf_sub) },
		{ "rf_config", offsetof(struct t_handover_block_info, rf_config) },
		{ "reserved0", offsetof(struct t_handover_block_info, reserved) },
		{ "reserved1", offsetof(struct t_handover_block_info, reserved) + 4 },
		{ "reserved2", offsetof(struct t_handover_block_info, reserved) + 8 },
		{ "reserved3", offsetof(struct t_handover_block_info, reserved) + 12 },
		/* the names this modem's firmware gives those words (version 1) */
		{ "platform", offsetof(struct t_handover_block_info, project_id) },
		{ "product", offsetof(struct t_handover_block_info, reserved) },
		{ "stage", offsetof(struct t_handover_block_info, reserved) + 4 },
	};
	char line[512];
	int lineno = 0;
	FILE *f;

	memset(h, 0, sizeof(*h));
	f = fopen(handover_path, "re");
	if (!f)
		die("%s: %s", handover_path, strerror(errno));
	while (fgets(line, sizeof(line), f)) {
		char *key = line, *val, *end;
		int known = 0;

		lineno++;
		while (isspace((unsigned char)*key))
			key++;
		if (!*key || *key == '#')
			continue;
		val = strchr(key, '=');
		if (!val)
			die("%s:%d: no '='", handover_path, lineno);
		*val++ = 0;
		for (end = key + strlen(key); end > key && isspace((unsigned char)end[-1]);)
			*--end = 0;
		while (isspace((unsigned char)*val))
			val++;
		for (end = val + strlen(val); end > val && isspace((unsigned char)end[-1]);)
			*--end = 0;

		for (size_t i = 0; i < sizeof(nums) / sizeof(nums[0]); i++) {
			if (strcmp(key, nums[i].key))
				continue;
			if (parse_u32(val, (u32 *)((char *)h + nums[i].off)))
				die("%s:%d: %s is not a number", handover_path, lineno, key);
			known = 1;
		}
		if (!strcmp(key, "from_device_tree")) {
			if (strcmp(val, "yes") && strcmp(val, "no"))
				die("%s:%d: from_device_tree is yes or no", handover_path, lineno);
			if (!strcmp(val, "yes"))
				handover_from_dt(h);
			known = 1;
		} else if (!strcmp(key, "cpid0") || !strcmp(key, "cpid1")) {
			if (strlen(val) > CPID_LEN)
				die("%s:%d: %s is longer than %d", handover_path, lineno, key, CPID_LEN);
			strcpy(h->cpid[key[4] - '0'], val);
			known = 1;
		} else if (!strcmp(key, "cpid0_file") || !strcmp(key, "cpid1_file")) {
			read_string_file(val, h->cpid[key[4] - '0'], CPID_LEN);
			known = 1;
		} else if (!strcmp(key, "cpsig")) {
			if (strlen(val) > CPSIG_LEN)
				die("%s:%d: cpsig is longer than %d", handover_path, lineno, CPSIG_LEN);
			strcpy(h->cpsig, val);
			known = 1;
		} else if (!strcmp(key, "cpsig_file")) {
			read_string_file(val, h->cpsig, CPSIG_LEN);
			known = 1;
		}
		if (!known)
			die("%s:%d: unknown key %s", handover_path, lineno, key);
	}
	fclose(f);
}

static void open_dev(void)
{
	dev_fd = open(dev_path, O_RDWR | O_CLOEXEC);
	if (dev_fd < 0)
		die("%s: %s", dev_path, strerror(errno));
}

static void check(int r, const char *what)
{
	if (r < 0)
		die("%s: %s", what, strerror(errno));
}

static int cmd_boot(void)
{
	struct boot_mode normal = { .idx = CP_BOOT_MODE_NORMAL };
	struct t_handover_block_info h;
	struct image img;
	struct cp_image ci;
	void *boot;

	load_toc(&img);
	if (handover_path)
		load_handover(&h);
	open_dev();

	if (handover_path) {
		check(ioctl(dev_fd, IOCTL_HANDOVER_BLOCK_INFO, &h), "handover block");
		say("handover block v%u: platform %u product %u stage %u major %u minor %u "
		    "sku %u, cpsig %s, IMEIs %s/%s", h.version, h.project_id, h.reserved[0],
		    h.reserved[1], h.major_id, h.minor_id, h.modem_sku,
		    h.cpsig[0] ? "set" : "empty", h.cpid[0][0] ? "set" : "empty",
		    h.cpid[1][0] ? "set" : "empty");
	}
	/* The CP's first-stage loader goes over SPI, as on stock */
	check(ioctl(dev_fd, IOCTL_SET_SPI_BOOT_MODE), "SPI boot mode");
	check(ioctl(dev_fd, IOCTL_POWER_ON), "power on");

	boot = entry_data(&img, img.boot);
	memset(&ci, 0, sizeof(ci));
	ci.binary = (unsigned long long)(uintptr_t)boot;
	ci.size = img.toc[img.boot].size;
	ci.len = ci.size;
	check(ioctl(dev_fd, IOCTL_LOAD_CP_IMAGE, &ci), "loading BOOT");
	free(boot);
	say("BOOT: %u bytes over SPI", ci.size);

	check(ioctl(dev_fd, IOCTL_START_CP_BOOTLOADER, &normal), "starting the bootloader");

	for (int i = 0; i < img.count; i++)
		if (i != img.boot)
			send_stage(&img, i);
	exchange(MSG(MSG_AP2CP, MSG_FINALIZE, 0, MSG_PASS),
		 MSG(MSG_CP2AP, MSG_FINALIZE, 0, MSG_PASS));

	if (ioctl(dev_fd, IOCTL_COMPLETE_NORMAL_BOOTUP) < 0) {
		int err = errno;

		/* puts the CP's own boot log into the kernel log */
		ioctl(dev_fd, IOCTL_GET_CP_BOOTLOG);
		die("the CP did not come up: %s", strerror(err));
	}
	ioctl(dev_fd, IOCTL_CLR_CP_BOOTLOG);
	say("CP online");
	close(img.bin_fd);
	close(dev_fd);
	return 0;
}

/*
 * A crashed CP keeps its reason. Samsung's dump path gets it: restart the
 * CP into dump mode, then READY and UPLOAD START answer with the dump size
 * and the reason. The dump itself is not fetched; the CP is powered off.
 */
static int cmd_crash_reason(void)
{
	struct boot_mode dump = { .idx = CP_BOOT_MODE_DUMP };
	struct {
		u16 cmd;
		u16 length;
	} __attribute__((packed)) hdr = { MSG(MSG_AP2CP, MSG_UPLOAD, 0, MSG_START), 0 };
	struct {
		u32 dump_size;
		u32 reason_len;
		char reason[513];
	} __attribute__((packed)) info;
	struct image img;
	struct cp_image ci;
	void *boot;
	ssize_t n;
	int err;

	load_toc(&img);
	open_dev();
	check(ioctl(dev_fd, IOCTL_POWER_RESET, &dump), "reset into dump mode");
	boot = entry_data(&img, img.boot);
	memset(&ci, 0, sizeof(ci));
	ci.binary = (unsigned long long)(uintptr_t)boot;
	ci.size = img.toc[img.boot].size;
	ci.len = ci.size;
	check(ioctl(dev_fd, IOCTL_LOAD_CP_IMAGE, &ci), "loading BOOT");
	free(boot);
	check(ioctl(dev_fd, IOCTL_START_CP_BOOTLOADER, &dump), "starting the bootloader for a dump");
	exchange(MSG(MSG_AP2CP, MSG_READY, 0, MSG_DUMP), MSG(MSG_CP2AP, MSG_READY, 0, MSG_DUMP));
	send_all(&hdr, sizeof(hdr), "UPLOAD START");
	err = wait_readable();
	if (err)
		die("no dump information: %s", strerror(-err));
	n = read(dev_fd, &hdr, sizeof(hdr));
	if (n != sizeof(hdr) || hdr.cmd != MSG(MSG_CP2AP, MSG_UPLOAD, 0, MSG_START))
		die("unexpected answer 0x%04x to UPLOAD START", hdr.cmd);
	memset(&info, 0, sizeof(info));
	n = read(dev_fd, &info, hdr.length < sizeof(info) - 1 ? hdr.length : sizeof(info) - 1);
	if (n < 8)
		die("short dump information (%zd bytes)", n);
	printf("dump size %u\nreason: %.*s\n", info.dump_size,
	       (int)(info.reason_len < 512 ? info.reason_len : 512), info.reason);
	ioctl(dev_fd, IOCTL_POWER_OFF);
	return 0;
}

static int cmd_status(void)
{
	int s;

	open_dev();
	s = ioctl(dev_fd, IOCTL_GET_CP_STATUS);
	check(s, "status");
	if (s >= 0 && (size_t)s < sizeof(cp_states) / sizeof(cp_states[0]))
		printf("%s\n", cp_states[s]);
	else
		printf("%d\n", s);
	return s == 4 ? 0 : 3;
}

static void usage(void)
{
	fputs("usage: wild-cbd [-d DEV] [-i MODEM_BIN] [-f NAME=FILE]... [-H HANDOVER_CONF]\n"
	      "                boot | poweroff | status | crash-reason | plan\n", stderr);
	exit(2);
}

int main(int argc, char **argv)
{
	const char *cmd;
	int opt;

	while ((opt = getopt(argc, argv, "d:i:f:H:h")) != -1) {
		switch (opt) {
		case 'd':
			dev_path = optarg;
			break;
		case 'i':
			bin_path = optarg;
			break;
		case 'H':
			handover_path = optarg;
			break;
		case 'f': {
			char *eq = strchr(optarg, '=');

			if (!eq || eq == optarg || eq - optarg > TOC_NAME_LEN || n_overrides == MAX_FILES)
				usage();
			memcpy(overrides[n_overrides].name, optarg, (size_t)(eq - optarg));
			overrides[n_overrides].name[eq - optarg] = 0;
			overrides[n_overrides++].path = eq + 1;
			break;
		}
		default:
			usage();
		}
	}
	if (optind != argc - 1)
		usage();
	cmd = argv[optind];

	/*
	 * cpif empties the boot channel's queues when a process named cbd
	 * closes it, even while others (rfsd) keep it open: a retry then
	 * starts without the last attempt's stale answers.
	 */
	prctl(PR_SET_NAME, "cbd", 0, 0, 0);

	if (!strcmp(cmd, "boot"))
		return cmd_boot();
	if (!strcmp(cmd, "status"))
		return cmd_status();
	if (!strcmp(cmd, "crash-reason"))
		return cmd_crash_reason();
	if (!strcmp(cmd, "poweroff")) {
		open_dev();
		check(ioctl(dev_fd, IOCTL_POWER_OFF), "power off");
		return 0;
	}
	if (!strcmp(cmd, "plan")) {
		struct image img;

		load_toc(&img);
		print_plan(&img);
		return 0;
	}
	usage();
	return 2;
}
