// SPDX-License-Identifier: MIT
/*
 * omamobile-fp-shim: LD_PRELOAD library for the Android binaries in the
 * Omamobile fingerprint chroot (device/cheetah/FINGERPRINT-RESEARCH.md).
 *
 * The chroot runs Google's fingerprint, Gatekeeper and KeyMint HALs,
 * storageproxyd, trusty_apploader and the two service managers unmodified,
 * without Android's init, property service, logd or SELinux. This library
 * stands in for those, and nothing else:
 *
 *  - properties: a directory with one file per property (OMAMOBILE_FP_PROPS,
 *    default /dev/__omamobile_props__), shared by every process in the
 *    chroot. The runner fills it from build.prop and its overrides;
 *    property_set() writes a file. Reads never fail, they find nothing.
 *  - logging: liblog's entry points print to stderr, which the runner sends
 *    to the journal.
 *  - SELinux: the kernel has no SELinux, so contexts are a fixed string and
 *    every access check passes. The chroot itself is the trust boundary.
 *  - binder: no LSM provides security contexts, so a binder node that asks
 *    for its callers' context (FLAT_BINDER_FLAG_TXN_SECURITY_CTX) would fail
 *    every transaction. The context manager falls back to the plain ioctl,
 *    and nodes never ask. Callers' contexts then come back NULL, so
 *    IPCThreadState::getCallingSid() answers the fixed context too.
 *  - services that do not exist here (power, sensors, stats, vold, thermal,
 *    suspend, the Pixel display HAL): lookups return nothing at once
 *    instead of waiting several seconds each (OMAMOBILE_FP_NO_SERVICES adds
 *    more name prefixes, comma separated).
 *  - wake locks: accepted and dropped.
 *  - the RPMB (Wild OS): storageproxyd speaks SG_IO version 3 to a SCSI
 *    generic node, and a kernel without CONFIG_CHR_DEV_SG has only the
 *    SCSI device's bsg node, which takes version 4 only. A version 3
 *    SG_IO on a character device that is not sg is rewritten as version 4.
 *  - UFS queries (Wild OS, OnePlus 6T): Qualcomm's librpmb reads UFS
 *    descriptors with UFS_IOCTL_QUERY, which only Qualcomm's kernels have;
 *    those reads are sent to mainline's ufs-bsg as UPIU query requests.
 *
 * Build with the Android NDK (bionic, aarch64), see bionic/Makefile.
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <grp.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>

#define EXPORT __attribute__((visibility("default")))

#define PROP_NAME_MAX	256	/* bionic allows long names for ro. props */
#define PROP_VALUE_MAX	92
#define FIXED_CONTEXT	"u:r:omamobile_fp:s0"

static const char *props_dir(void)
{
	const char *d = getenv("OMAMOBILE_FP_PROPS");

	return d && *d ? d : "/dev/__omamobile_props__";
}

/* ------------------------------------------------------------------ */
/* logging                                                             */

static int log_min_prio = -1;

static int min_prio(void)
{
	if (log_min_prio < 0) {
		const char *s = getenv("OMAMOBILE_FP_LOGLEVEL");

		/* android_LogPriority: 2 verbose .. 4 info .. 7 fatal */
		log_min_prio = s && *s ? atoi(s) : 3;
	}
	return log_min_prio;
}

static void log_line(int prio, const char *tag, const char *msg)
{
	static const char letters[] = "??VDIWEFS";
	char c = prio >= 0 && prio < (int)sizeof(letters) - 1 ? letters[prio] : '?';

	if (prio < min_prio())
		return;
	dprintf(STDERR_FILENO, "%c %s[%d]: %s\n", c, tag ? tag : "-", gettid(),
		msg ? msg : "");
}

struct __android_log_message {
	size_t struct_size;
	int32_t buffer_id;
	int32_t priority;
	const char *tag;
	const char *file;
	uint32_t line;
	const char *message;
};

EXPORT void __android_log_write_log_message(struct __android_log_message *m)
{
	if (m)
		log_line(m->priority, m->tag, m->message);
}

EXPORT int __android_log_write(int prio, const char *tag, const char *text)
{
	log_line(prio, tag, text);
	return 1;
}

EXPORT int __android_log_buf_write(int buf, int prio, const char *tag,
				   const char *text)
{
	(void)buf;
	log_line(prio, tag, text);
	return 1;
}

EXPORT int __android_log_vprint(int prio, const char *tag, const char *fmt,
				va_list ap)
{
	char buf[1024];

	if (prio < min_prio())
		return 0;
	vsnprintf(buf, sizeof(buf), fmt, ap);
	log_line(prio, tag, buf);
	return 1;
}

EXPORT int __android_log_print(int prio, const char *tag, const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __android_log_vprint(prio, tag, fmt, ap);
	va_end(ap);
	return ret;
}

EXPORT int __android_log_buf_print(int buf, int prio, const char *tag,
				   const char *fmt, ...)
{
	va_list ap;
	int ret;

	(void)buf;
	va_start(ap, fmt);
	ret = __android_log_vprint(prio, tag, fmt, ap);
	va_end(ap);
	return ret;
}

EXPORT void __android_log_assert(const char *cond, const char *tag,
				 const char *fmt, ...)
{
	char buf[1024] = "assertion failed";
	va_list ap;

	if (fmt) {
		va_start(ap, fmt);
		vsnprintf(buf, sizeof(buf), fmt, ap);
		va_end(ap);
	} else if (cond) {
		snprintf(buf, sizeof(buf), "assertion failed: %s", cond);
	}
	log_line(7, tag, buf);
	abort();
}

EXPORT int __android_log_is_loggable(int prio, const char *tag, int def)
{
	(void)tag;
	(void)def;
	return prio >= min_prio();
}

EXPORT int __android_log_is_loggable_len(int prio, const char *tag,
					 size_t len, int def)
{
	(void)len;
	return __android_log_is_loggable(prio, tag, def);
}

/* ------------------------------------------------------------------ */
/* properties                                                          */

/*
 * prop_info is opaque to callers; ours holds just the name. Entries are
 * never freed, so pointers stay valid, as bionic's do.
 */
struct prop_info {
	struct prop_info *next;
	char name[PROP_NAME_MAX];
};

static struct prop_info *prop_cache;
static pthread_mutex_t prop_lock = PTHREAD_MUTEX_INITIALIZER;

static bool prop_name_ok(const char *name)
{
	size_t len = name ? strlen(name) : 0;

	if (!len || len >= PROP_NAME_MAX || name[0] == '.')
		return false;
	return !strchr(name, '/') && !strstr(name, "..");
}

static int prop_path(const char *name, char *path, size_t size)
{
	int n = snprintf(path, size, "%s/%s", props_dir(), name);

	return n > 0 && (size_t)n < size ? 0 : -1;
}

/* Value into value[PROP_VALUE_MAX]; length, or -1 if unset. */
static int prop_read(const char *name, char *value)
{
	char path[PATH_MAX];
	ssize_t n;
	int fd;

	value[0] = '\0';
	if (!prop_name_ok(name) || prop_path(name, path, sizeof(path)))
		return -1;
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	n = read(fd, value, PROP_VALUE_MAX - 1);
	close(fd);
	if (n < 0)
		n = 0;
	value[n] = '\0';
	while (n > 0 && value[n - 1] == '\n')
		value[--n] = '\0';
	return (int)n;
}

static uint32_t prop_serial(const char *name)
{
	char path[PATH_MAX];
	struct stat st;

	if (!prop_name_ok(name) || prop_path(name, path, sizeof(path)) ||
	    stat(path, &st))
		return 0;
	/* changes whenever the file is rewritten */
	return (uint32_t)(st.st_mtim.tv_nsec ^ st.st_mtim.tv_sec ^ st.st_ino);
}

static const struct prop_info *prop_get_info(const char *name)
{
	struct prop_info *pi;

	pthread_mutex_lock(&prop_lock);
	for (pi = prop_cache; pi; pi = pi->next)
		if (!strcmp(pi->name, name))
			break;
	if (!pi) {
		pi = calloc(1, sizeof(*pi));
		if (pi) {
			snprintf(pi->name, sizeof(pi->name), "%s", name);
			pi->next = prop_cache;
			prop_cache = pi;
		}
	}
	pthread_mutex_unlock(&prop_lock);
	return pi;
}

EXPORT const struct prop_info *__system_property_find(const char *name)
{
	char value[PROP_VALUE_MAX];

	if (prop_read(name, value) < 0)
		return NULL;
	return prop_get_info(name);
}

EXPORT int __system_property_get(const char *name, char *value)
{
	int n = prop_read(name, value);

	return n < 0 ? 0 : n;
}

EXPORT int __system_property_read(const struct prop_info *pi, char *name,
				  char *value)
{
	if (name)
		snprintf(name, 32, "%s", pi->name);	/* legacy PROP_NAME_MAX */
	return __system_property_get(pi->name, value);
}

EXPORT void __system_property_read_callback(const struct prop_info *pi,
	void (*cb)(void *cookie, const char *name, const char *value,
		   uint32_t serial),
	void *cookie)
{
	char value[PROP_VALUE_MAX];

	prop_read(pi->name, value);
	cb(cookie, pi->name, value, prop_serial(pi->name));
}

EXPORT uint32_t __system_property_serial(const struct prop_info *pi)
{
	return prop_serial(pi->name);
}

EXPORT uint32_t __system_property_area_serial(void)
{
	struct stat st;

	if (stat(props_dir(), &st))
		return 0;
	return (uint32_t)(st.st_mtim.tv_nsec ^ st.st_mtim.tv_sec);
}

EXPORT int __system_property_foreach(void (*cb)(const struct prop_info *pi,
						void *cookie),
				     void *cookie)
{
	const struct prop_info *pi;
	struct dirent *de;
	DIR *dir = opendir(props_dir());

	if (!dir)
		return -1;
	while ((de = readdir(dir))) {
		if (de->d_name[0] == '.')
			continue;
		pi = prop_get_info(de->d_name);
		if (pi)
			cb(pi, cookie);
	}
	closedir(dir);
	return 0;
}

EXPORT int __system_property_set(const char *name, const char *value)
{
	char path[PATH_MAX], tmp[PATH_MAX];
	size_t len = value ? strlen(value) : 0;
	int fd;

	if (!prop_name_ok(name) || prop_path(name, path, sizeof(path)))
		return -1;
	/* ro. properties are write-once, as with Android's property service */
	if (!strncmp(name, "ro.", 3) && !access(path, F_OK))
		return -1;
	if (len >= PROP_VALUE_MAX && strncmp(name, "ro.", 3))
		return -1;
	if (snprintf(tmp, sizeof(tmp), "%s/.%s.%d", props_dir(), name,
		     getpid()) >= (int)sizeof(tmp))
		return -1;
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0)
		return -1;
	if (len && write(fd, value, len) != (ssize_t)len) {
		close(fd);
		unlink(tmp);
		return -1;
	}
	close(fd);
	if (rename(tmp, path)) {
		unlink(tmp);
		return -1;
	}
	log_line(4, "omamobile-fp-shim", name);
	return 0;
}

/* Poll: property changes are rare and the waits are short. */
EXPORT bool __system_property_wait(const struct prop_info *pi,
				   uint32_t old_serial, uint32_t *new_serial,
				   const struct timespec *timeout)
{
	struct timespec end, now;
	uint32_t serial;

	clock_gettime(CLOCK_MONOTONIC, &end);
	if (timeout) {
		end.tv_sec += timeout->tv_sec;
		end.tv_nsec += timeout->tv_nsec;
		if (end.tv_nsec >= 1000000000L) {
			end.tv_sec++;
			end.tv_nsec -= 1000000000L;
		}
	}
	for (;;) {
		serial = pi ? prop_serial(pi->name) : __system_property_area_serial();
		if (serial != old_serial) {
			*new_serial = serial;
			return true;
		}
		clock_gettime(CLOCK_MONOTONIC, &now);
		if (timeout && (now.tv_sec > end.tv_sec ||
				(now.tv_sec == end.tv_sec && now.tv_nsec >= end.tv_nsec)))
			return false;
		usleep(20000);
	}
}

EXPORT uint32_t __system_property_wait_any(uint32_t old_serial)
{
	uint32_t serial;

	__system_property_wait(NULL, old_serial, &serial, NULL);
	return serial;
}

/* ------------------------------------------------------------------ */
/* SELinux (libselinux)                                                */

static int fixed_context(char **con)
{
	*con = strdup(FIXED_CONTEXT);
	return *con ? 0 : -1;
}

EXPORT int is_selinux_enabled(void) { return 0; }
EXPORT int security_getenforce(void) { return 0; }
EXPORT int getcon(char **con) { return fixed_context(con); }
EXPORT int getprevcon(char **con) { return fixed_context(con); }
EXPORT int getpidcon(pid_t pid, char **con) { (void)pid; return fixed_context(con); }
EXPORT int getpeercon(int fd, char **con) { (void)fd; return fixed_context(con); }
EXPORT int getfilecon(const char *path, char **con) { (void)path; return fixed_context(con); }
EXPORT int lgetfilecon(const char *path, char **con) { (void)path; return fixed_context(con); }
EXPORT int fgetfilecon(int fd, char **con) { (void)fd; return fixed_context(con); }
EXPORT void freecon(char *con) { free(con); }
EXPORT int setcon(const char *con) { (void)con; return 0; }
EXPORT int setexeccon(const char *con) { (void)con; return 0; }
EXPORT int setfscreatecon(const char *con) { (void)con; return 0; }
EXPORT int selinux_check_access(const char *scon, const char *tcon,
				const char *tclass, const char *perm,
				void *auditdata)
{
	(void)scon; (void)tcon; (void)tclass; (void)perm; (void)auditdata;
	return 0;
}
EXPORT int selinux_status_open(int fallback) { (void)fallback; return 0; }
EXPORT int selinux_status_updated(void) { return 0; }
EXPORT void selinux_status_close(void) { }
EXPORT int selinux_android_restorecon(const char *path, unsigned int flags)
{
	(void)path; (void)flags;
	return 0;
}

/* Opaque handles: callers only pass them back to selabel_lookup(). */
static char selabel_dummy;

EXPORT void *selinux_android_service_context_handle(void) { return &selabel_dummy; }
EXPORT void *selinux_android_hw_service_context_handle(void) { return &selabel_dummy; }
EXPORT void *selinux_android_vendor_service_context_handle(void) { return &selabel_dummy; }
EXPORT void *selinux_android_file_context_handle(void) { return &selabel_dummy; }
EXPORT void *selinux_android_prop_context_handle(void) { return &selabel_dummy; }
EXPORT void *selabel_open(unsigned int backend, const void *opts, unsigned int n)
{
	(void)backend; (void)opts; (void)n;
	return &selabel_dummy;
}
EXPORT void selabel_close(void *h) { (void)h; }
EXPORT int selabel_lookup(void *h, char **con, const char *key, int type)
{
	(void)h; (void)key; (void)type;
	return fixed_context(con);
}
EXPORT void selinux_set_callback(int type, void *cb) { (void)type; (void)cb; }

/* ------------------------------------------------------------------ */
/* binder                                                              */

/* _IOW('b', 13, struct flat_binder_object), 24 bytes on 64-bit */
#define BINDER_SET_CONTEXT_MGR_EXT	_IOW('b', 13, char[24])

typedef int (*ioctl_fn)(int, int, ...);

/* ------------------------------------------------------------------ */
/* SG_IO v3 on a bsg node (Wild OS)                                    */

/*
 * The layouts are the kernel's UAPI (scsi/sg.h, linux/bsg.h), copied so the
 * shim builds against any bionic. Only flat transfers are rewritten: an
 * iovec request keeps its EINVAL, which is what the bsg driver says too.
 */
#define SG_IO_			0x2285
#define SCSI_GENERIC_MAJOR_	21
#define SG_DXFER_NONE_		(-1)
#define SG_DXFER_TO_DEV_	(-2)
#define SG_DXFER_FROM_DEV_	(-3)

struct sg_io_hdr_ {
	int interface_id;
	int dxfer_direction;
	unsigned char cmd_len;
	unsigned char mx_sb_len;
	unsigned short iovec_count;
	unsigned int dxfer_len;
	void *dxferp;
	unsigned char *cmdp;
	void *sbp;
	unsigned int timeout;
	unsigned int flags;
	int pack_id;
	void *usr_ptr;
	unsigned char status;
	unsigned char masked_status;
	unsigned char msg_status;
	unsigned char sb_len_wr;
	unsigned short host_status;
	unsigned short driver_status;
	int resid;
	unsigned int duration;
	unsigned int info;
};

struct sg_io_v4_ {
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

_Static_assert(sizeof(struct sg_io_hdr_) == 88, "sg_io_hdr layout");
_Static_assert(sizeof(struct sg_io_v4_) == 160, "sg_io_v4 layout");

/* A character device that is not SCSI generic: the bsg node. */
static bool is_bsg(int fd)
{
	struct stat st;

	return !fstat(fd, &st) && S_ISCHR(st.st_mode) &&
	       major(st.st_rdev) != SCSI_GENERIC_MAJOR_;
}

static int sg_io_v3_on_bsg(ioctl_fn real_ioctl, int fd, struct sg_io_hdr_ *h)
{
	struct sg_io_v4_ v4;
	int rc;

	if (h->iovec_count) {
		errno = EINVAL;
		return -1;
	}
	memset(&v4, 0, sizeof(v4));
	v4.guard = 'Q';
	v4.request_len = h->cmd_len;
	v4.request = (uintptr_t)h->cmdp;
	v4.max_response_len = h->mx_sb_len;
	v4.response = (uintptr_t)h->sbp;
	v4.timeout = h->timeout;
	if (h->dxfer_direction == SG_DXFER_TO_DEV_) {
		v4.dout_xfer_len = h->dxfer_len;
		v4.dout_xferp = (uintptr_t)h->dxferp;
	} else if (h->dxfer_direction == SG_DXFER_FROM_DEV_) {
		v4.din_xfer_len = h->dxfer_len;
		v4.din_xferp = (uintptr_t)h->dxferp;
	} else if (h->dxfer_direction != SG_DXFER_NONE_) {
		/* both ways at once: bsg refuses it as well */
		errno = EOPNOTSUPP;
		return -1;
	}
	rc = real_ioctl(fd, SG_IO_, &v4);
	if (rc)
		return rc;
	h->status = (unsigned char)v4.device_status;
	h->masked_status = (unsigned char)((v4.device_status >> 1) & 0x7f);
	h->msg_status = 0;
	h->sb_len_wr = (unsigned char)v4.response_len;
	h->host_status = (unsigned short)v4.transport_status;
	h->driver_status = (unsigned short)v4.driver_status;
	h->resid = h->dxfer_direction == SG_DXFER_TO_DEV_ ? v4.dout_resid : v4.din_resid;
	h->duration = v4.duration;
	h->info = v4.info;
	return 0;
}

/* ------------------------------------------------------------------ */
/* UFS_IOCTL_QUERY through ufs-bsg (Wild OS, OnePlus 6T)               */

/*
 * Qualcomm's librpmb (qseecomd) reads UFS descriptors, attributes and flags
 * with UFS_IOCTL_QUERY on a SCSI generic node, an ioctl only Qualcomm's
 * kernels have. Mainline offers the same read queries as UPIU requests on
 * /dev/bsg/ufs-bsg0, so they are sent there. Reads only, as the vendor ioctl
 * itself allowed. Layouts from the vendor's uapi/scsi/ufs/ioctl.h and
 * mainline's uapi/scsi/scsi_bsg_ufs.h.
 */
#define UFS_IOCTL_QUERY_		0x5388
#define UFS_QUERY_READ_DESC_		0x01
#define UFS_QUERY_READ_ATTR_		0x03
#define UFS_QUERY_READ_FLAG_		0x05
#define UFS_DESC_UNIT_			0x02
#define UFS_RPMB_WLUN_UPIU_		0xc4
#define UPIU_QUERY_REQ_			0x16
#define UPIU_QUERY_STD_READ_		0x01

struct ufs_ioctl_query_ {
	uint32_t opcode;
	uint8_t idn;
	uint16_t buf_size;
	uint8_t buffer[];
};

struct utp_upiu_req_ {
	uint8_t transaction_code, flags, lun, task_tag;
	uint8_t command_set_type, query_function, response, status;
	uint8_t ehs_length, device_information;
	uint16_t data_segment_length;
	uint8_t opcode, idn, index, selector;
	uint16_t reserved_osf, length;
	uint32_t value;
	uint32_t reserved[2];
} __attribute__((packed));

struct ufs_bsg_request_ {
	uint32_t msgcode;
	struct utp_upiu_req_ upiu_req;
} __attribute__((packed));

struct ufs_bsg_reply_ {
	int32_t result;
	uint32_t reply_payload_rcv_len;
	struct utp_upiu_req_ upiu_rsp;
} __attribute__((packed));

_Static_assert(sizeof(struct utp_upiu_req_) == 32, "utp_upiu_req layout");

static int ufs_query_via_bsg(ioctl_fn real_ioctl, struct ufs_ioctl_query_ *q)
{
	static int bsg = -1;
	struct ufs_bsg_request_ req;
	struct ufs_bsg_reply_ rsp;
	struct sg_io_v4_ v4;
	int rc;

	if (q->opcode != UFS_QUERY_READ_DESC_ && q->opcode != UFS_QUERY_READ_ATTR_ &&
	    q->opcode != UFS_QUERY_READ_FLAG_) {
		errno = EINVAL;
		return -1;
	}
	if (bsg < 0)
		bsg = open("/dev/bsg/ufs-bsg0", O_RDWR | O_CLOEXEC);
	if (bsg < 0)
		return -1;

	memset(&req, 0, sizeof(req));
	memset(&rsp, 0, sizeof(rsp));
	req.msgcode = UPIU_QUERY_REQ_;
	req.upiu_req.transaction_code = UPIU_QUERY_REQ_;
	req.upiu_req.query_function = UPIU_QUERY_STD_READ_;
	req.upiu_req.opcode = (uint8_t)q->opcode;
	req.upiu_req.idn = q->idn;
	/* The vendor ioctl took the unit from the node it was called on;
	 * librpmb asks only about the RPMB well-known unit. */
	req.upiu_req.index = q->idn == UFS_DESC_UNIT_ &&
			     q->opcode == UFS_QUERY_READ_DESC_ ? UFS_RPMB_WLUN_UPIU_ : 0;
	if (q->opcode == UFS_QUERY_READ_DESC_)
		req.upiu_req.length = htons(q->buf_size);

	memset(&v4, 0, sizeof(v4));
	v4.guard = 'Q';
	v4.protocol = 0;	/* BSG_PROTOCOL_SCSI */
	v4.subprotocol = 2;	/* BSG_SUB_PROTOCOL_SCSI_TRANSPORT */
	v4.request_len = sizeof(req);
	v4.request = (uintptr_t)&req;
	v4.max_response_len = sizeof(rsp);
	v4.response = (uintptr_t)&rsp;
	if (q->opcode == UFS_QUERY_READ_DESC_) {
		v4.din_xfer_len = q->buf_size;
		v4.din_xferp = (uintptr_t)q->buffer;
	}
	v4.timeout = 30000;

	rc = real_ioctl(bsg, SG_IO_, &v4);
	if (rc || rsp.result) {
		if (!rc)
			errno = EIO;
		return -1;
	}
	if (q->opcode == UFS_QUERY_READ_DESC_) {
		q->buf_size = rsp.reply_payload_rcv_len ? rsp.reply_payload_rcv_len : q->buf_size;
	} else if (q->opcode == UFS_QUERY_READ_ATTR_) {
		uint32_t v = ntohl(rsp.upiu_rsp.value);

		memcpy(q->buffer, &v, q->buf_size < 4 ? q->buf_size : 4);
	} else {
		q->buffer[0] = (uint8_t)(ntohl(rsp.upiu_rsp.value) & 0xff);
	}
	return 0;
}

EXPORT int ioctl(int fd, int request, ...)
{
	static ioctl_fn real_ioctl;
	va_list ap;
	void *arg;

	va_start(ap, request);
	arg = va_arg(ap, void *);
	va_end(ap);

	/*
	 * Make the context manager use BINDER_SET_CONTEXT_MGR, without
	 * FLAT_BINDER_FLAG_TXN_SECURITY_CTX; libbinder falls back on error.
	 */
	if ((unsigned int)request == (unsigned int)BINDER_SET_CONTEXT_MGR_EXT) {
		errno = EINVAL;
		return -1;
	}
	if (!real_ioctl)
		real_ioctl = (ioctl_fn)dlsym(RTLD_NEXT, "ioctl");
	if ((unsigned int)request == SG_IO_ && arg &&
	    ((struct sg_io_hdr_ *)arg)->interface_id == 'S' && is_bsg(fd))
		return sg_io_v3_on_bsg(real_ioctl, fd, arg);
	if ((unsigned int)request == UFS_IOCTL_QUERY_ && arg)
		return ufs_query_via_bsg(real_ioctl, arg);
	return real_ioctl(fd, request, arg);
}

/*
 * android::IPCThreadState::getCallingSid() const. With no context in the
 * transaction it returns NULL, and the vendor service manager, inside a
 * synchronous call, aborts ("Did not get context from PID ...") instead of
 * asking getpidcon(). Answer with the same fixed context getpidcon() gives;
 * a real context, if one ever arrives, still wins.
 */
typedef const char *(*calling_sid_fn)(const void *self);

EXPORT const char *_ZNK7android14IPCThreadState13getCallingSidEv(const void *self)
{
	static calling_sid_fn real_calling_sid;
	const char *sid = NULL;

	if (!real_calling_sid)
		real_calling_sid = (calling_sid_fn)dlsym(RTLD_NEXT,
			"_ZNK7android14IPCThreadState13getCallingSidEv");
	if (real_calling_sid)
		sid = real_calling_sid(self);
	return sid ? sid : FIXED_CONTEXT;
}

struct AIBinder;

EXPORT void AIBinder_setRequestingSid(struct AIBinder *binder, bool requesting)
{
	(void)binder;
	(void)requesting;
}

/* android::BBinder::setRequestingSid(bool) */
EXPORT void bbinder_set_requesting_sid(void *self, bool requesting)
	__asm__("_ZN7android7BBinder17setRequestingSidEb");
void bbinder_set_requesting_sid(void *self, bool requesting)
{
	(void)self;
	(void)requesting;
}

/* ------------------------------------------------------------------ */
/* service lookups                                                     */

static const char *const absent_services[] = {
	"android.hardware.power.",
	"aidl.google.hardware.power.",
	"android.frameworks.sensorservice.",
	"android.frameworks.stats.",
	"android.system.vold.",
	"android.system.suspend.",
	"android.hardware.thermal.",
	"com.google.hardware.pixel.display.",
	"vold",
	NULL
};

static bool service_absent(const char *name)
{
	const char *extra = getenv("OMAMOBILE_FP_NO_SERVICES");
	size_t i;

	if (!name)
		return false;
	for (i = 0; absent_services[i]; i++)
		if (!strncmp(name, absent_services[i], strlen(absent_services[i])))
			return true;
	while (extra && *extra) {
		const char *end = strchr(extra, ',');
		size_t len = end ? (size_t)(end - extra) : strlen(extra);

		if (len && !strncmp(name, extra, len))
			return true;
		extra = end ? end + 1 : NULL;
	}
	return false;
}

/*
 * OMAMOBILE_FP_ABSENT_PARK=1: a lookup of an absent service from any thread
 * but the main one never returns, as on Android when a service never
 * registers. Broadcom's gpsd retries its sensor service from a new thread
 * each time a lookup fails, tens of thousands of times a minute; parked,
 * that retry thread just waits. The main thread still gets "no service" at
 * once (blocking it would stop gpsd before its event loop). Off unless set.
 */
static void absent_park(void)
{
	const char *s = getenv("OMAMOBILE_FP_ABSENT_PARK");

	if (!s || strcmp(s, "1") || gettid() == getpid())
		return;
	for (;;)
		pause();
}

typedef struct AIBinder *(*sm_get_fn)(const char *);
typedef bool (*sm_declared_fn)(const char *);

#define SM_FORWARD(fn, type, absent)					\
EXPORT type fn(const char *name)					\
{									\
	static type (*real)(const char *);				\
									\
	if (service_absent(name)) {					\
		log_line(4, "omamobile-fp-shim", name);			\
		absent_park();						\
		return absent;						\
	}								\
	if (!real)							\
		real = (type (*)(const char *))dlsym(RTLD_NEXT, #fn);	\
	return real ? real(name) : absent;				\
}

SM_FORWARD(AServiceManager_getService, struct AIBinder *, NULL)
SM_FORWARD(AServiceManager_checkService, struct AIBinder *, NULL)
SM_FORWARD(AServiceManager_waitForService, struct AIBinder *, NULL)
SM_FORWARD(AServiceManager_isDeclared, bool, false)

/* ------------------------------------------------------------------ */
/* wake locks (libhardware_legacy)                                     */

EXPORT int acquire_wake_lock(int lock, const char *id)
{
	(void)lock;
	(void)id;
	return 0;
}

EXPORT int release_wake_lock(const char *id)
{
	(void)id;
	return 0;
}

/* ------------------------------------------------------------------ */
/* identity changes (OnePlus 6T qseecomd)                              */

/*
 * qseecomd starts as root and switches to Android's system user, keeping
 * its capabilities. In the sandbox it already runs with only the
 * capabilities it needs, and Android's system uid is a real user on the
 * host (the phone's owner), so the runner sets OMAMOBILE_FP_KEEP_IDS for it
 * and the switch is answered as done without happening.
 */
static bool keep_ids(void)
{
	static int keep = -1;

	if (keep < 0) {
		const char *s = getenv("OMAMOBILE_FP_KEEP_IDS");

		keep = s && *s == '1';
	}
	return keep;
}

#define KEEP_ID_FORWARD(name, proto, args)                                  \
	EXPORT int name proto                                               \
	{                                                                   \
		static int (*real) proto;                                   \
		if (keep_ids())                                             \
			return 0;                                           \
		if (!real)                                                  \
			real = (int (*) proto)dlsym(RTLD_NEXT, #name);      \
		if (!real) {                                                \
			errno = ENOSYS;                                     \
			return -1;                                          \
		}                                                           \
		return real args;                                           \
	}

KEEP_ID_FORWARD(setuid, (uid_t uid), (uid))
KEEP_ID_FORWARD(setgid, (gid_t gid), (gid))
KEEP_ID_FORWARD(setresuid, (uid_t r, uid_t e, uid_t s), (r, e, s))
KEEP_ID_FORWARD(setresgid, (gid_t r, gid_t e, gid_t s), (r, e, s))
KEEP_ID_FORWARD(setgroups, (size_t n, const gid_t *list), (n, list))
