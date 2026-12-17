/*
 * Talks to stock Trusty from Linux the way the Pixel 6 fingerprint stack
 * does, one step at a time, so each step can be tried on its own:
 *
 *   tipc-probe ports [port ...]   connect to each port and close again
 *   tipc-probe load <g6.app>      hand a TA package to the Trusty apploader
 *   tipc-probe hello [--start [n]] open the Goodix TA and share its buffer;
 *                                 --start also sends ta_start and holds
 *                                 the session for n seconds
 *   tipc-probe send <hex> ...     ta_start, then each HAL command buffer
 *
 * Options before the command: -d <tipc device> (default /dev/trusty-ipc-dev0),
 * -H <dma heap> (default /dev/dma_heap/system).
 *
 * The framing below was read from the stock vendor libgf_hal.so
 * (CP3A.261005.002.A1): goodix::TrustyApp and CaEntry::trustyInit. The
 * apploader messages follow AOSP system/core/trusty/apploader.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

/*
 * Copied from the out-of-tree trusty driver's uapi (linux/trusty/ipc.h) and
 * from linux/dma-heap.h and linux/dma-buf.h, so the tool builds against any
 * libc headers and cannot silently pick up a different struct layout.
 */
struct trusty_shm {
	int32_t fd;
	uint32_t transfer;
};

struct tipc_send_msg_req {
	uint64_t iov;
	uint64_t shm;
	uint64_t iov_cnt;
	uint64_t shm_cnt;
};

#define TRUSTY_SHARE 0
#define TIPC_IOC_CONNECT _IOW('r', 0x80, char *)
#define TIPC_IOC_SEND_MSG _IOW('r', 0x81, struct tipc_send_msg_req)

struct dma_heap_allocation_data {
	uint64_t len;
	uint32_t fd;
	uint32_t fd_flags;
	uint64_t heap_flags;
};

#define DMA_HEAP_IOCTL_ALLOC _IOWR('H', 0x0, struct dma_heap_allocation_data)

struct dma_buf_sync {
	uint64_t flags;
};

#define DMA_BUF_SYNC_RW 3
#define DMA_BUF_SYNC_START 0
#define DMA_BUF_SYNC_END 4
#define DMA_BUF_IOCTL_SYNC _IOW('b', 0, struct dma_buf_sync)

#define APPLOADER_PORT "com.android.trusty.apploader"
#define APPLOADER_CMD_LOAD_APPLICATION 0
#define APPLOADER_RESP_BIT 1

#define GOODIX_PORT "com.goodix.fingerprint.test"

/* Message types in the 8-byte Goodix header {type, length}. */
#define GF_MSG_SHARE 2
#define GF_MSG_SHARE_ACK 3
#define GF_MSG_REQUEST 4
#define GF_MSG_RESPONSE 5

/* libgf_hal sizes its buffer as round_up(400 KiB + one page, page). */
#define GF_SHM_PAYLOAD 0x64000

/* libgf_hal waits this long for every TA reply. */
#define GF_REPLY_TIMEOUT_MS 30000

static const char *tipc_dev = "/dev/trusty-ipc-dev0";
static const char *heap_dev = "/dev/dma_heap/system";

static const char *const apploader_errors[] = {
	"no error", "unknown command", "invalid command", "no memory",
	"verification failed", "loading failed", "already exists",
	"internal error", "invalid version", "policy violation",
	"not encrypted",
};

static int tipc_connect(const char *port)
{
	int fd = open(tipc_dev, O_RDWR | O_CLOEXEC);

	if (fd < 0)
		return -errno;
	if (ioctl(fd, TIPC_IOC_CONNECT, port) < 0) {
		int err = -errno;

		close(fd);
		return err;
	}
	return fd;
}

static ssize_t tipc_send(int fd, struct iovec *iov, int iov_cnt,
			 struct trusty_shm *shm, int shm_cnt)
{
	struct tipc_send_msg_req req = {
		.iov = (uintptr_t)iov,
		.shm = (uintptr_t)shm,
		.iov_cnt = iov_cnt,
		.shm_cnt = shm_cnt,
	};
	ssize_t rc = ioctl(fd, TIPC_IOC_SEND_MSG, &req);

	return rc < 0 ? -errno : rc;
}

static int wait_readable(int fd, int timeout_ms)
{
	struct pollfd p = { .fd = fd, .events = POLLIN };
	int rc = poll(&p, 1, timeout_ms);

	if (rc < 0)
		return -errno;
	if (rc == 0)
		return -ETIMEDOUT;
	return (p.revents & POLLIN) ? 0 : -EPIPE;
}

static size_t page_round(size_t n)
{
	size_t page = (size_t)sysconf(_SC_PAGESIZE);

	return (n + page - 1) & ~(page - 1);
}

static int heap_alloc(size_t len)
{
	struct dma_heap_allocation_data a = {
		.len = len,
		.fd_flags = O_RDWR | O_CLOEXEC,
	};
	int heap = open(heap_dev, O_RDONLY | O_CLOEXEC);

	if (heap < 0) {
		fprintf(stderr, "%s: %s (is system_heap loaded?)\n", heap_dev,
			strerror(errno));
		return -1;
	}
	if (ioctl(heap, DMA_HEAP_IOCTL_ALLOC, &a) < 0) {
		fprintf(stderr, "dma heap alloc %zu: %s\n", len, strerror(errno));
		close(heap);
		return -1;
	}
	close(heap);
	return (int)a.fd;
}

/* The system heap is cached, so CPU writes must be flushed before Trusty reads. */
static void buf_sync(int fd, uint64_t phase)
{
	struct dma_buf_sync s = { .flags = DMA_BUF_SYNC_RW | phase };

	ioctl(fd, DMA_BUF_IOCTL_SYNC, &s);
}

static int cmd_ports(int argc, char **argv)
{
	/*
	 * Never list com.android.trusty.storage.proxy: that is the port
	 * storageproxyd serves, and a stray connection there can make Trusty
	 * route secure storage traffic to this tool.
	 */
	static const char *const known[] = {
		APPLOADER_PORT,
		GOODIX_PORT,
		"com.android.trusty.keymaster",
		"com.android.trusty.gatekeeper",
		"com.android.trusty.hwkey",
	};
	const char *const *ports = argc ? (const char *const *)argv : known;
	int n = argc ? argc : (int)(sizeof(known) / sizeof(known[0]));
	int i, bad = 0;

	for (i = 0; i < n; i++) {
		int fd;

		if (strstr(ports[i], "storage")) {
			printf("%-40s skipped (secure storage port)\n", ports[i]);
			continue;
		}
		fd = tipc_connect(ports[i]);
		if (fd < 0) {
			printf("%-40s %s\n", ports[i], strerror(-fd));
			bad = 1;
			continue;
		}
		printf("%-40s connected\n", ports[i]);
		close(fd);
	}
	return bad;
}

static int cmd_load(const char *path)
{
	struct {
		uint32_t cmd;
		uint64_t package_size;
	} __attribute__((packed)) req = { .cmd = APPLOADER_CMD_LOAD_APPLICATION };
	struct {
		uint32_t cmd;
		uint32_t error;
	} __attribute__((packed)) resp;
	struct iovec iov = { &req, sizeof(req) };
	struct trusty_shm shm = { .transfer = TRUSTY_SHARE };
	struct stat st;
	size_t len, done = 0;
	void *map;
	int file, buf, tipc;
	ssize_t rc;

	file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0 || fstat(file, &st) < 0 || st.st_size <= 0) {
		fprintf(stderr, "%s: %s\n", path, strerror(errno));
		return 1;
	}
	len = page_round((size_t)st.st_size);
	buf = heap_alloc(len);
	if (buf < 0)
		return 1;
	map = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, buf, 0);
	if (map == MAP_FAILED) {
		fprintf(stderr, "mmap: %s\n", strerror(errno));
		return 1;
	}
	buf_sync(buf, DMA_BUF_SYNC_START);
	while (done < (size_t)st.st_size) {
		rc = pread(file, (char *)map + done, st.st_size - done, done);
		if (rc <= 0) {
			fprintf(stderr, "read %s: %s\n", path, rc ? strerror(errno) : "short");
			return 1;
		}
		done += rc;
	}
	buf_sync(buf, DMA_BUF_SYNC_END);
	munmap(map, len);
	close(file);

	tipc = tipc_connect(APPLOADER_PORT);
	if (tipc < 0) {
		fprintf(stderr, "connect %s: %s\n", APPLOADER_PORT, strerror(-tipc));
		return 1;
	}
	req.package_size = (uint64_t)st.st_size;
	shm.fd = buf;
	rc = tipc_send(tipc, &iov, 1, &shm, 1);
	if (rc != (ssize_t)sizeof(req)) {
		fprintf(stderr, "send load request: %s\n",
			rc < 0 ? strerror(-rc) : "short write");
		return 1;
	}
	rc = wait_readable(tipc, GF_REPLY_TIMEOUT_MS);
	if (rc == 0)
		rc = read(tipc, &resp, sizeof(resp));
	if (rc != (ssize_t)sizeof(resp) ||
	    resp.cmd != (APPLOADER_CMD_LOAD_APPLICATION | APPLOADER_RESP_BIT)) {
		fprintf(stderr, "bad apploader reply (%zd)\n", rc);
		return 1;
	}
	printf("apploader: %s (%u)\n",
	       resp.error < sizeof(apploader_errors) / sizeof(apploader_errors[0]) ?
		       apploader_errors[resp.error] : "unknown",
	       resp.error);
	/* Already loaded counts as success: the HAL may have raced us. */
	return resp.error == 0 || resp.error == 6 ? 0 : 1;
}

struct gf_ta {
	int tipc;
	int buf;
	uint8_t *shm;
	size_t len;
};

static int gf_open(struct gf_ta *ta)
{
	uint32_t hdr[2], ack;
	struct iovec iov[2] = {
		{ &hdr[0], 4 },
		{ &hdr[1], 4 },
	};
	struct trusty_shm shm = { .transfer = TRUSTY_SHARE };
	ssize_t rc;

	ta->len = page_round(GF_SHM_PAYLOAD + (size_t)sysconf(_SC_PAGESIZE));
	ta->tipc = tipc_connect(GOODIX_PORT);
	if (ta->tipc < 0) {
		fprintf(stderr, "connect %s: %s (run load first?)\n", GOODIX_PORT,
			strerror(-ta->tipc));
		return -1;
	}
	ta->buf = heap_alloc(ta->len);
	if (ta->buf < 0)
		return -1;

	hdr[0] = GF_MSG_SHARE;
	hdr[1] = (uint32_t)ta->len;
	shm.fd = ta->buf;
	rc = tipc_send(ta->tipc, iov, 2, &shm, 1);
	if (rc != 8) {
		fprintf(stderr, "share buffer: %s\n", rc < 0 ? strerror(-rc) : "short write");
		return -1;
	}
	rc = wait_readable(ta->tipc, GF_REPLY_TIMEOUT_MS);
	if (rc == 0)
		rc = read(ta->tipc, &ack, sizeof(ack));
	if (rc != 4 || ack != GF_MSG_SHARE_ACK) {
		fprintf(stderr, "share ack: rc %zd type %u\n", rc, rc == 4 ? ack : 0);
		return -1;
	}
	ta->shm = mmap(NULL, ta->len, PROT_READ | PROT_WRITE, MAP_SHARED, ta->buf, 0);
	if (ta->shm == MAP_FAILED) {
		fprintf(stderr, "mmap: %s\n", strerror(errno));
		return -1;
	}
	printf("goodix TA: connected, %zu byte buffer shared\n", ta->len);
	return 0;
}

/* Same contract as goodix::TrustyApp::TrustyRpc: payload in, reply out, both through the buffer. */
static ssize_t gf_rpc(struct gf_ta *ta, const void *req, uint32_t req_len,
		      void *resp, uint32_t resp_cap)
{
	uint32_t hdr[2];
	struct iovec iov[2] = {
		{ &hdr[0], 4 },
		{ &hdr[1], 4 },
	};
	ssize_t rc;

	if (req_len > ta->len)
		return -EMSGSIZE;
	buf_sync(ta->buf, DMA_BUF_SYNC_START);
	memcpy(ta->shm, req, req_len);
	buf_sync(ta->buf, DMA_BUF_SYNC_END);

	hdr[0] = GF_MSG_REQUEST;
	hdr[1] = req_len;
	rc = tipc_send(ta->tipc, iov, 2, NULL, 0);
	if (rc != 8)
		return rc < 0 ? rc : -EIO;
	rc = wait_readable(ta->tipc, GF_REPLY_TIMEOUT_MS);
	if (rc)
		return rc;
	rc = readv(ta->tipc, iov, 2);
	if (rc != 8)
		return rc < 0 ? -errno : -EIO;
	if (hdr[0] != GF_MSG_RESPONSE || hdr[1] > resp_cap) {
		fprintf(stderr, "reply type %u length %u\n", hdr[0], hdr[1]);
		return -EPROTO;
	}
	buf_sync(ta->buf, DMA_BUF_SYNC_START);
	memcpy(resp, ta->shm, hdr[1]);
	buf_sync(ta->buf, DMA_BUF_SYNC_END);
	return hdr[1];
}

static int gf_word(struct gf_ta *ta, const char cmd[8])
{
	uint8_t reply[4];
	ssize_t rc = gf_rpc(ta, cmd, 8, reply, sizeof(reply));

	if (rc < 0) {
		fprintf(stderr, "%.8s: %s\n", cmd, strerror((int)-rc));
		return -1;
	}
	printf("%.8s: %zd byte reply", cmd, rc);
	for (ssize_t i = 0; i < rc; i++)
		printf(" %02x", reply[i]);
	printf("\n");
	return 0;
}

static int cmd_hello(int start, int hold)
{
	struct gf_ta ta = { .tipc = -1, .buf = -1 };
	int rc;

	if (gf_open(&ta))
		return 1;
	if (!start)
		return 0;
	/*
	 * ta_start makes the TA bring up the sensor, so it is opt-in. Exit is
	 * sent even after a failed start, as the HAL does on shutdown, to leave
	 * the TA idle for whoever opens it next.
	 */
	rc = gf_word(&ta, "ta_start");
	/*
	 * No ta__exit here: the TA faults handling it unless the HAL's own
	 * init sequence ran first. Closing the channel leaves it idle.
	 */
	if (hold > 0)
		sleep(hold);
	return rc ? 1 : 0;
}

static int hexval(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c |= 0x20;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/*
 * Each argument is one command buffer in hex, sent as the HAL's
 * HalContext::invokeCommand does: the reply overwrites the buffer, and the
 * TA's result code is the u32 at offset 12.
 */
static int cmd_send(int argc, char **argv)
{
	static uint8_t buf[GF_SHM_PAYLOAD];
	struct gf_ta ta = { .tipc = -1, .buf = -1 };
	int i;

	if (gf_open(&ta) || gf_word(&ta, "ta_start"))
		return 1;
	for (i = 0; i < argc; i++) {
		size_t n = 0, k;
		const char *h = argv[i];
		ssize_t rc;

		for (; h[0] && h[1] && n < sizeof(buf); h += 2) {
			int a = hexval(h[0]), b = hexval(h[1]);

			if (a < 0 || b < 0) {
				fprintf(stderr, "bad hex in argument %d\n", i + 1);
				return 1;
			}
			buf[n++] = (uint8_t)(a << 4 | b);
		}
		rc = gf_rpc(&ta, buf, (uint32_t)n, buf, sizeof(buf));
		if (rc < 0) {
			fprintf(stderr, "command %d: %s\n", i + 1, strerror((int)-rc));
			return 1;
		}
		printf("command %d: %zd byte reply", i + 1, rc);
		if (rc >= 16) {
			uint32_t result;

			memcpy(&result, buf + 12, 4);
			printf(", result %u", result);
		}
		printf("\n");
		for (k = 0; k < (size_t)rc && k < 256; k++)
			printf("%02x%s", buf[k], (k % 32 == 31) ? "\n" : "");
		printf("\n");
	}
	return 0;
}

static void usage(void)
{
	fprintf(stderr,
		"usage: tipc-probe [-d tipc-dev] [-H heap] ports [port ...]\n"
		"       tipc-probe [-d tipc-dev] [-H heap] load <app package>\n"
		"       tipc-probe [-d tipc-dev] [-H heap] hello [--start [hold-seconds]]\n"
		"       tipc-probe [-d tipc-dev] [-H heap] send <hex command> ...\n");
	exit(2);
}

int main(int argc, char **argv)
{
	int i = 1;

	while (i + 1 < argc && argv[i][0] == '-') {
		if (!strcmp(argv[i], "-d"))
			tipc_dev = argv[i + 1];
		else if (!strcmp(argv[i], "-H"))
			heap_dev = argv[i + 1];
		else
			usage();
		i += 2;
	}
	if (i >= argc)
		usage();
	if (!strcmp(argv[i], "ports"))
		return cmd_ports(argc - i - 1, argv + i + 1);
	if (!strcmp(argv[i], "load") && i + 2 == argc)
		return cmd_load(argv[i + 1]);
	if (!strcmp(argv[i], "send") && i + 1 < argc)
		return cmd_send(argc - i - 1, argv + i + 1);
	if (!strcmp(argv[i], "hello"))
		return cmd_hello(i + 1 < argc && !strcmp(argv[i + 1], "--start"),
				 i + 2 < argc ? atoi(argv[i + 2]) : 0);
	usage();
	return 2;
}
