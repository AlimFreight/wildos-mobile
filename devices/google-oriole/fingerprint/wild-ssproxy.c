/*
 * Secure storage proxy for stock Trusty on the Pixel 6, standing in for
 * Android's storageproxyd (AOSP system/core/trusty/storage/proxy, whose wire
 * format this follows). Trusty's storage TA cannot finish starting without
 * a proxy, and every TA that keeps state (the apploader's rollback versions,
 * the Goodix TA's secure object) blocks until it does.
 *
 *   wild-ssproxy [-d tipc-dev] [-p data-dir] [-r rpmb-bsg] [-v] [--rpmb-write]
 *
 * Files go under data-dir (default /var/lib/wildos-trusty-ss), never under
 * Android's /data or the persist partition. RPMB is opened read only in
 * spirit: frames that would change it (key programming, authenticated data
 * write, config write) are refused and logged unless --rpmb-write is given.
 * The RPMB holds stock Android's rollback counters and tamper-proof storage,
 * and a write cannot be undone, so writing stays an explicit decision.
 */
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#define TIPC_IOC_CONNECT _IOW('r', 0x80, char *)

/* linux/bsg.h; copied so the static build does not depend on libc headers. */
struct sg_io_v4 {
	int32_t guard;
	uint32_t protocol;
	uint32_t subprotocol;
	uint32_t request_len;
	uint64_t request;
	uint64_t request_tag;
	uint32_t request_attr;
	uint32_t request_priority;
	uint32_t request_extra;
	uint32_t max_response_len;
	uint64_t response;
	uint32_t dout_iovec_count;
	uint32_t dout_xfer_len;
	uint32_t din_iovec_count;
	uint32_t din_xfer_len;
	uint64_t dout_xferp;
	uint64_t din_xferp;
	uint32_t timeout;
	uint32_t flags;
	uint64_t usr_ptr;
	uint32_t spare_in;
	uint32_t driver_status;
	uint32_t transport_status;
	uint32_t device_status;
	uint32_t retry_delay;
	uint32_t info;
	uint32_t duration;
	uint32_t response_len;
	int32_t din_resid;
	int32_t dout_resid;
	uint64_t generated_tag;
	uint32_t spare_out;
	uint32_t padding;
};
#define SG_IO 0x2285

#define STORAGE_DISK_PROXY_PORT "com.android.trusty.storage.proxy"

enum {
	STORAGE_RESP_BIT = 1,
	STORAGE_FILE_DELETE = 1 << 1,
	STORAGE_FILE_OPEN = 2 << 1,
	STORAGE_FILE_CLOSE = 3 << 1,
	STORAGE_FILE_READ = 4 << 1,
	STORAGE_FILE_WRITE = 5 << 1,
	STORAGE_FILE_GET_SIZE = 6 << 1,
	STORAGE_FILE_SET_SIZE = 7 << 1,
	STORAGE_RPMB_SEND = 8 << 1,
	STORAGE_FILE_GET_MAX_SIZE = 12 << 1,
};

enum {
	STORAGE_NO_ERROR = 0,
	STORAGE_ERR_GENERIC = 1,
	STORAGE_ERR_NOT_VALID = 2,
	STORAGE_ERR_UNIMPLEMENTED = 3,
	STORAGE_ERR_ACCESS = 4,
	STORAGE_ERR_NOT_FOUND = 5,
	STORAGE_ERR_EXIST = 6,
};

#define STORAGE_FILE_OPEN_CREATE (1U << 0)
#define STORAGE_FILE_OPEN_CREATE_EXCLUSIVE (1U << 1)
#define STORAGE_FILE_OPEN_TRUNCATE (1U << 2)

struct storage_msg {
	uint32_t cmd;
	uint32_t op_id;
	uint32_t flags;
	uint32_t size;
	int32_t result;
	uint32_t reserved;
};

struct storage_rpmb_send_req {
	uint32_t reliable_write_size;
	uint32_t write_size;
	uint32_t read_size;
	uint32_t reserved;
};

#define MAX_REQ 4096
#define MAX_READ 4096
#define RPMB_FRAME 512
/* JEDEC RPMB request types, big-endian in the last two bytes of a frame. */
#define RPMB_REQ_KEY_PROGRAM 1
#define RPMB_REQ_COUNTER_READ 2
#define RPMB_REQ_DATA_WRITE 3
#define RPMB_REQ_DATA_READ 4
#define RPMB_REQ_RESULT_READ 5
#define RPMB_REQ_CONFIG_WRITE 6
#define RPMB_REQ_CONFIG_READ 7

static const char *tipc_dev = "/dev/trusty-ipc-dev0";
static const char *data_dir = "/var/lib/wildos-trusty-ss";
static const char *rpmb_dev = "/dev/bsg/0:0:0:49476";
static int allow_rpmb_write;
static int verbose;
static int tipc_fd = -1;
static int rpmb_fd = -1;

static void say(const char *fmt, ...)
{
	struct timespec ts;
	va_list ap;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	fprintf(stderr, "[%5ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

static int respond(struct storage_msg *msg, const void *out, size_t len)
{
	struct iovec iov[2] = { { msg, sizeof(*msg) }, { (void *)out, len } };

	msg->cmd |= STORAGE_RESP_BIT;
	if (writev(tipc_fd, iov, out ? 2 : 1) < 0) {
		say("respond 0x%x: %s", msg->cmd, strerror(errno));
		return -1;
	}
	return 0;
}

static int fail(struct storage_msg *msg, int err)
{
	msg->result = err;
	return respond(msg, NULL, 0);
}

static int errno_to_storage(int e)
{
	switch (e) {
	case 0:
		return STORAGE_NO_ERROR;
	case EBADF:
	case EINVAL:
	case ENOTDIR:
	case EISDIR:
	case ENAMETOOLONG:
		return STORAGE_ERR_NOT_VALID;
	case ENOENT:
		return STORAGE_ERR_NOT_FOUND;
	case EEXIST:
		return STORAGE_ERR_EXIST;
	case EPERM:
	case EACCES:
		return STORAGE_ERR_ACCESS;
	default:
		return STORAGE_ERR_GENERIC;
	}
}

/*
 * Trusty names files relative to the proxy root ("0", "persist/0"); refuse
 * anything that could climb out of it.
 */
static int build_path(char *out, size_t cap, const char *name, size_t name_len)
{
	if (!name_len || memchr(name, 0, name_len) || name[0] == '/' ||
	    strstr(name, "..") ||
	    (size_t)snprintf(out, cap, "%s/%.*s", data_dir, (int)name_len, name) >= cap)
		return -1;
	return 0;
}

static void mkparent(const char *path)
{
	char tmp[512];
	char *slash;

	snprintf(tmp, sizeof(tmp), "%s", path);
	slash = strrchr(tmp, '/');
	if (slash && slash != tmp) {
		*slash = 0;
		mkdir(tmp, 0700);
	}
}

static int file_open(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	uint32_t flags, handle;
	char path[512];
	int oflags = O_RDWR | O_CLOEXEC;
	int fd;

	if (len < 4)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	memcpy(&flags, req, 4);
	if (build_path(path, sizeof(path), (const char *)req + 4, len - 4))
		return fail(msg, STORAGE_ERR_NOT_VALID);
	if (flags & STORAGE_FILE_OPEN_TRUNCATE)
		oflags |= O_TRUNC;
	if (flags & STORAGE_FILE_OPEN_CREATE) {
		oflags |= O_CREAT;
		if (flags & STORAGE_FILE_OPEN_CREATE_EXCLUSIVE)
			oflags |= O_EXCL;
		mkparent(path);
	}
	fd = open(path, oflags, 0600);
	if (fd < 0) {
		int e = errno;

		say("open %s flags 0x%x: %s", path, flags, strerror(e));
		return fail(msg, errno_to_storage(e));
	}
	say("open %s flags 0x%x -> %d", path, flags, fd);
	handle = (uint32_t)fd;
	msg->result = STORAGE_NO_ERROR;
	return respond(msg, &handle, sizeof(handle));
}

static int file_delete(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	char path[512];

	if (len < 4 || build_path(path, sizeof(path), (const char *)req + 4, len - 4))
		return fail(msg, STORAGE_ERR_NOT_VALID);
	if (unlink(path) < 0) {
		int e = errno;

		say("delete %s: %s", path, strerror(e));
		return fail(msg, errno_to_storage(e));
	}
	say("delete %s", path);
	return fail(msg, STORAGE_NO_ERROR);
}

/* Handles are our own fds; only accept ones above the standard streams. */
static int handle_fd(const uint8_t *p)
{
	uint32_t h;

	memcpy(&h, p, 4);
	return h > 2 && h != (uint32_t)tipc_fd && h != (uint32_t)rpmb_fd ? (int)h : -1;
}

static int file_close(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	int fd;

	if (len != 4 || (fd = handle_fd(req)) < 0)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	fsync(fd);
	if (close(fd) < 0)
		return fail(msg, errno_to_storage(errno));
	if (verbose)
		say("close %d", fd);
	return fail(msg, STORAGE_NO_ERROR);
}

static int file_read(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	static uint8_t buf[MAX_READ];
	uint32_t size;
	uint64_t off;
	ssize_t done = 0, rc;
	int fd;

	if (len != 16 || (fd = handle_fd(req)) < 0)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	memcpy(&size, req + 4, 4);
	memcpy(&off, req + 8, 8);
	if (size > MAX_READ)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	while ((size_t)done < size) {
		rc = pread(fd, buf + done, size - done, off + done);
		if (rc < 0) {
			if (errno == EINTR)
				continue;
			return fail(msg, errno_to_storage(errno));
		}
		if (!rc)
			break;
		done += rc;
	}
	if (verbose)
		say("read fd %d off %llu size %u -> %zd", fd, (unsigned long long)off, size, done);
	msg->result = STORAGE_NO_ERROR;
	return respond(msg, buf, done);
}

static int file_write(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	uint64_t off;
	size_t n, done = 0;
	ssize_t rc;
	int fd;

	if (len < 16 || (fd = handle_fd(req + 8)) < 0)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	memcpy(&off, req, 8);
	n = len - 16;
	while (done < n) {
		rc = pwrite(fd, req + 16 + done, n - done, off + done);
		if (rc < 0) {
			if (errno == EINTR)
				continue;
			return fail(msg, errno_to_storage(errno));
		}
		done += rc;
	}
	if (msg->flags & 0x4)
		fsync(fd);
	if (verbose)
		say("write fd %d off %llu size %zu", fd, (unsigned long long)off, n);
	return fail(msg, STORAGE_NO_ERROR);
}

static int file_size(struct storage_msg *msg, const uint8_t *req, size_t len, int max)
{
	struct stat st;
	uint64_t size;
	int fd;

	if (len != 4 || (fd = handle_fd(req)) < 0)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	if (fstat(fd, &st) < 0)
		return fail(msg, errno_to_storage(errno));
	/* storageproxyd's default cap for file-backed storage. */
	size = max ? 0x10000000000ULL : (uint64_t)st.st_size;
	msg->result = STORAGE_NO_ERROR;
	return respond(msg, &size, sizeof(size));
}

static int file_set_size(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	uint64_t size;
	int fd;

	if (len != 12 || (fd = handle_fd(req + 8)) < 0)
		return fail(msg, STORAGE_ERR_NOT_VALID);
	memcpy(&size, req, 8);
	if (ftruncate(fd, (off_t)size) < 0)
		return fail(msg, errno_to_storage(errno));
	if (verbose)
		say("set size fd %d %llu", fd, (unsigned long long)size);
	return fail(msg, STORAGE_NO_ERROR);
}

static unsigned frame_type(const uint8_t *frame)
{
	return (unsigned)frame[510] << 8 | frame[511];
}

static int scsi_sec(int out, void *buf, uint32_t len)
{
	/* SECURITY PROTOCOL IN (A2h) / OUT (B5h), protocol ECh, RPMB region 0. */
	uint8_t cdb[12] = { out ? 0xB5 : 0xA2, 0xEC, 0x00, 0x01, 0, 0,
			    len >> 24, len >> 16, len >> 8, len, 0, 0 };
	uint8_t sense[32];
	struct sg_io_v4 io = {
		.guard = 'Q',
		.request_len = sizeof(cdb),
		.request = (uintptr_t)cdb,
		.max_response_len = sizeof(sense),
		.response = (uintptr_t)sense,
		.timeout = 20000,
	};

	if (out) {
		io.dout_xfer_len = len;
		io.dout_xferp = (uintptr_t)buf;
	} else {
		io.din_xfer_len = len;
		io.din_xferp = (uintptr_t)buf;
	}
	int tries = 4;

again:
	if (ioctl(rpmb_fd, SG_IO, &io) < 0)
		return -errno;
	/*
	 * The first command after a UFS reset gets UNIT ATTENTION; storageproxyd
	 * retries those too. Only the security protocol command is repeated,
	 * so a write is never sent twice (writes stop at the first try).
	 */
	if (io.device_status == 2 && (sense[2] & 0xf) == 6 && --tries > 0 &&
	    (!out || !allow_rpmb_write)) {
		say("rpmb %s: unit attention %02x/%02x, retrying", out ? "out" : "in",
		    sense[12], sense[13]);
		goto again;
	}
	if (io.device_status || io.transport_status || io.driver_status) {
		say("rpmb %s: status dev 0x%x transport 0x%x driver 0x%x sense %02x/%02x/%02x",
		     out ? "out" : "in", io.device_status, io.transport_status,
		     io.driver_status, sense[2] & 0xf, sense[12], sense[13]);
		return -EIO;
	}
	return 0;
}

static int rpmb_send(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	static uint8_t resp[MAX_READ];
	struct storage_rpmb_send_req r;
	const uint8_t *frames;
	size_t i;

	if (len < sizeof(r))
		return fail(msg, STORAGE_ERR_NOT_VALID);
	memcpy(&r, req, sizeof(r));
	frames = req + sizeof(r);
	if (len != sizeof(r) + r.reliable_write_size + r.write_size ||
	    r.reliable_write_size % RPMB_FRAME || r.write_size % RPMB_FRAME ||
	    r.read_size % RPMB_FRAME || r.read_size > sizeof(resp))
		return fail(msg, STORAGE_ERR_NOT_VALID);

	for (i = 0; i < r.reliable_write_size + r.write_size; i += RPMB_FRAME) {
		unsigned t = frame_type(frames + i);
		int writes = t == RPMB_REQ_KEY_PROGRAM || t == RPMB_REQ_DATA_WRITE ||
			     t == RPMB_REQ_CONFIG_WRITE;

		say("rpmb frame %zu type %u addr %u count %u%s", i / RPMB_FRAME, t,
		     (unsigned)frames[i + 504] << 8 | frames[i + 505],
		     (unsigned)frames[i + 506] << 8 | frames[i + 507],
		     writes && !allow_rpmb_write ? " REFUSED (write)" : "");
		if (writes && !allow_rpmb_write)
			return fail(msg, STORAGE_ERR_ACCESS);
		/* A result read only makes sense straight after a write we sent. */
		if (t == RPMB_REQ_RESULT_READ && !r.reliable_write_size && !allow_rpmb_write)
			return fail(msg, STORAGE_ERR_ACCESS);
	}
	if (r.reliable_write_size &&
	    scsi_sec(1, (void *)frames, r.reliable_write_size) < 0)
		return fail(msg, STORAGE_ERR_GENERIC);
	if (r.write_size &&
	    scsi_sec(1, (void *)(frames + r.reliable_write_size), r.write_size) < 0)
		return fail(msg, STORAGE_ERR_GENERIC);
	if (r.read_size) {
		if (scsi_sec(0, resp, r.read_size) < 0)
			return fail(msg, STORAGE_ERR_GENERIC);
		for (i = 0; i < r.read_size; i += RPMB_FRAME)
			say("rpmb resp %zu type 0x%04x result 0x%04x counter %u", i / RPMB_FRAME,
			     frame_type(resp + i),
			     (unsigned)resp[i + 508] << 8 | resp[i + 509],
			     (unsigned)resp[i + 500] << 24 | resp[i + 501] << 16 |
				     resp[i + 502] << 8 | resp[i + 503]);
	}
	msg->result = STORAGE_NO_ERROR;
	return respond(msg, resp, r.read_size);
}

static int handle(struct storage_msg *msg, const uint8_t *req, size_t len)
{
	if (verbose)
		say("cmd 0x%x op %u flags 0x%x len %zu", msg->cmd, msg->op_id, msg->flags, len);
	switch (msg->cmd) {
	case STORAGE_FILE_OPEN:
		return file_open(msg, req, len);
	case STORAGE_FILE_DELETE:
		return file_delete(msg, req, len);
	case STORAGE_FILE_CLOSE:
		return file_close(msg, req, len);
	case STORAGE_FILE_READ:
		return file_read(msg, req, len);
	case STORAGE_FILE_WRITE:
		return file_write(msg, req, len);
	case STORAGE_FILE_GET_SIZE:
		return file_size(msg, req, len, 0);
	case STORAGE_FILE_GET_MAX_SIZE:
		return file_size(msg, req, len, 1);
	case STORAGE_FILE_SET_SIZE:
		return file_set_size(msg, req, len);
	case STORAGE_RPMB_SEND:
		return rpmb_send(msg, req, len);
	default:
		say("unhandled cmd 0x%x", msg->cmd);
		return fail(msg, STORAGE_ERR_UNIMPLEMENTED);
	}
}

int main(int argc, char **argv)
{
	static const struct option lopts[] = {
		{ "rpmb-write", no_argument, NULL, 'W' },
		{ 0, 0, 0, 0 },
	};
	static uint8_t req[MAX_REQ + 1];
	struct storage_msg msg;
	int opt;

	while ((opt = getopt_long(argc, argv, "d:p:r:v", lopts, NULL)) != -1) {
		switch (opt) {
		case 'd': tipc_dev = optarg; break;
		case 'p': data_dir = optarg; break;
		case 'r': rpmb_dev = optarg; break;
		case 'v': verbose = 1; break;
		case 'W': allow_rpmb_write = 1; break;
		default:
			fprintf(stderr, "usage: wild-ssproxy [-d tipc-dev] [-p dir] [-r rpmb-bsg] [-v] [--rpmb-write]\n");
			return 2;
		}
	}
	setvbuf(stderr, NULL, _IOLBF, 0);
	umask(077);
	if (mkdir(data_dir, 0700) < 0 && errno != EEXIST) {
		say("%s: %s", data_dir, strerror(errno));
		return 1;
	}
	rpmb_fd = open(rpmb_dev, O_RDWR | O_CLOEXEC);
	if (rpmb_fd < 0) {
		say("%s: %s", rpmb_dev, strerror(errno));
		return 1;
	}
reconnect:
	tipc_fd = open(tipc_dev, O_RDWR | O_CLOEXEC);
	if (tipc_fd < 0 || ioctl(tipc_fd, TIPC_IOC_CONNECT, STORAGE_DISK_PROXY_PORT) < 0) {
		say("connect %s: %s", STORAGE_DISK_PROXY_PORT, strerror(errno));
		return 1;
	}
	say("serving %s from %s, rpmb %s (%s)", STORAGE_DISK_PROXY_PORT, data_dir,
	     rpmb_dev, allow_rpmb_write ? "read-write" : "writes refused");
	for (;;) {
		struct iovec iov[2] = { { &msg, sizeof(msg) }, { req, MAX_REQ } };
		ssize_t rc = readv(tipc_fd, iov, 2);

		if (rc < 0) {
			if (errno == EINTR)
				continue;
			say("read: %s", strerror(errno));
			/*
			 * Trusty's storage TA drops the channel when its own init
			 * fails and serves a fresh one later, as it does when
			 * storageproxyd restarts on Android.
			 */
			if (errno == ENOTCONN || errno == EPIPE || errno == ECONNRESET) {
				close(tipc_fd);
				sleep(2);
				goto reconnect;
			}
			return 1;
		}
		if ((size_t)rc < sizeof(msg) || msg.size != (uint32_t)rc) {
			say("malformed message (%zd bytes, size field %u)", rc, msg.size);
			return 1;
		}
		rc -= sizeof(msg);
		req[rc] = 0;
		if (handle(&msg, req, (size_t)rc))
			return 1;
	}
}
