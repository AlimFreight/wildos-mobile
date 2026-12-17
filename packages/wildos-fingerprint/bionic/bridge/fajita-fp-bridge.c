// SPDX-License-Identifier: MIT
/*
 * Copyright (c) 2026 Derek Ross and Omamobile contributors (the socket,
 * protocol, UI state and touchscreen code, from omamobile-fp-bridge.c)
 * Copyright (c) 2026 Wild OS contributors
 *
 * fajita-fp-bridge: the OnePlus 6T's fingerprint bridge. It loads OnePlus's
 * legacy fingerprint HAL module (goodix.fod.sdm845.so, libhardware
 * fingerprint_device_t, module API 2.1) into itself, as Android 11's
 * android.hardware.biometrics.fingerprint@2.1-service does, and serves
 * fprintd's omamobile_udfps driver the same line protocol as the Pixel's
 * bridge (omamobile-fp-bridge.c), so fprintd, the shell and Settings need
 * nothing of their own for this phone:
 *
 *   -> ENROLL | AUTH | LIST | DELETE <id> | CANCEL | RESETLOCKOUT | STATUS
 *   <- READY <x> <y> <radius>              on connect: the sensor, panel pixels
 *      FINGER NEEDED | FINGER DOWN | FINGER UP
 *      ACQUIRED <code> <vendor>            AIDL AcquiredInfo numbering
 *      PROGRESS <id> <remaining>
 *      ENROLLED <id>                       ENROLL done
 *      MATCH <id> | NOMATCH                AUTH done
 *      LIST [<id>...]                      LIST done
 *      DELETED <id>                        DELETE done
 *      LOCKOUT <ms>                        AUTH or ENROLL done; -1: permanent
 *      ERROR <code>                        the operation ended (5: canceled)
 *      OK                                  RESETLOCKOUT, STATUS done
 *
 * One operation at a time; one client at a time (a new connection replaces
 * the old one and cancels its operation). The socket is root-only. The
 * --ui-state JSON is the Pixel bridge's, field for field.
 *
 * What Android's framework did for a 2.1 HAL and this program does instead:
 *  - the codes: the legacy HAL numbers acquired info from 0 (GOOD) and
 *    vendor codes from 1000; the client speaks the AIDL numbering the
 *    Pixel's HAL uses, so they are translated here;
 *  - lockout: a 2.1 HAL counts nothing, FingerprintService did (5 failures
 *    lock for 30 s, 20 until the PIN). Without it a finger could be tried
 *    forever. RESETLOCKOUT clears it; only root reaches the socket, and the
 *    runner's resetlockout helper checks the PIN first;
 *  - the finger: on the 6T the HAL hears about a touch from the kernel's
 *    goodix_oneplus_fp netlink, which fires when someone writes the
 *    driver's touch attribute; it then waits for ui_ready, written once the
 *    panel is bright at the sensor, and times the capture out without it.
 *    The panel's high brightness mode is ours to drive (--hbm): the HAL's
 *    own hbm, notify_dim and aod writes land in the runner's fake /sys.
 *
 * The HAL calls its notify callback from its own threads and sometimes from
 * inside a call, and its entry points are not safe against each other: the
 * callback only queues the message on a pipe, and every HAL call is made
 * from the main loop, as the Pixel bridge does with its binder callbacks.
 *
 * A bionic executable built without Android's build system: _start hands the
 * arguments to __libc_init() as bionic's crtbegin does (bionic/Makefile,
 * target fajita, API 30 for the 6T's Android 11 runtime).
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* --- bionic start-up --- */

typedef struct {
	void (**preinit_array)(void);
	void (**init_array)(void);
	void (**fini_array)(void);
	size_t preinit_array_count;
	size_t init_array_count;
	size_t fini_array_count;
} structors_array_t;

extern void __libc_init(void *raw_args, void (*onexit)(void),
			int (*slingshot)(int, char **, char **),
			structors_array_t const *const structors)
	__attribute__((noreturn));
int main(int argc, char **argv, char **envp);

/* The linker runs DT_INIT_ARRAY itself for a dynamic executable. */
static const structors_array_t structors;

__attribute__((used, noreturn)) void fajita_start_main(void *raw_args)
{
	__libc_init(raw_args, NULL, main, &structors);
}

__asm__(".text\n"
	".global _start\n"
	".type _start, %function\n"
	"_start:\n"
	"	mov x0, sp\n"
	"	b fajita_start_main\n");

/* --- libhardware: hardware.h and fingerprint.h (LP64) --- */

struct hw_module_t;
struct hw_device_t;
struct hw_module_methods_t {
	int (*open)(const struct hw_module_t *module, const char *id, struct hw_device_t **device);
};
struct hw_module_t {
	uint32_t tag;
	uint16_t module_api_version;
	uint16_t hal_api_version;
	const char *id;
	const char *name;
	const char *author;
	struct hw_module_methods_t *methods;
	void *dso;
	uint64_t reserved[32 - 7];
};
struct hw_device_t {
	uint32_t tag;
	uint32_t version;
	struct hw_module_t *module;
	uint64_t reserved[12];
	int (*close)(struct hw_device_t *device);
};

/* hw_auth_token_t: authenticator_type and timestamp are big-endian. */
typedef struct __attribute__((packed)) {
	uint8_t version;
	uint64_t challenge;
	uint64_t user_id;
	uint64_t authenticator_id;
	uint32_t authenticator_type;
	uint64_t timestamp;
	uint8_t hmac[32];
} hw_auth_token_t;
_Static_assert(sizeof(hw_auth_token_t) == 69, "hw_auth_token_t is 69 bytes packed");

#define HW_AUTH_PASSWORD	1

typedef struct { uint32_t gid, fid; } fp_finger_t;
typedef struct {
	int type;
	union {
		int error;
		struct { fp_finger_t finger; uint32_t samples_remaining; uint64_t msg; } enroll;
		struct { fp_finger_t finger; uint32_t remaining_templates; } enumerated;
		struct { fp_finger_t finger; uint32_t remaining_templates; } removed;
		struct { int acquired_info; } acquired;
		struct { fp_finger_t finger; hw_auth_token_t hat; } authenticated;
	} data;
} fp_msg_t;
typedef void (*fp_notify_t)(const fp_msg_t *msg);

struct fp_device {
	struct hw_device_t common;
	fp_notify_t notify;
	int (*set_notify)(struct fp_device *dev, fp_notify_t notify);
	uint64_t (*pre_enroll)(struct fp_device *dev);
	int (*enroll)(struct fp_device *dev, const hw_auth_token_t *hat, uint32_t gid,
		      uint32_t timeout_sec);
	int (*post_enroll)(struct fp_device *dev);
	uint64_t (*get_authenticator_id)(struct fp_device *dev);
	int (*cancel)(struct fp_device *dev);
	int (*enumerate)(struct fp_device *dev);
	int (*remove)(struct fp_device *dev, uint32_t gid, uint32_t fid);
	int (*set_active_group)(struct fp_device *dev, uint32_t gid, const char *store_path);
	int (*authenticate)(struct fp_device *dev, uint64_t operation_id, uint32_t gid);
	void *reserved[4];
};

/* fingerprint_msg_type_t */
#define MSG_ERROR		(-1)
#define MSG_ACQUIRED		1
#define MSG_TEMPLATE_ENROLLING	3
#define MSG_TEMPLATE_REMOVED	4
#define MSG_AUTHENTICATED	5
#define MSG_TEMPLATE_ENUMERATING 6

/* fingerprint_error_t; 1 to 6 are the AIDL Error's numbers too */
#define ERR_HW_UNAVAILABLE	1
#define ERR_UNABLE_TO_PROCESS	2
#define ERR_TIMEOUT		3
#define ERR_CANCELED		5
#define ERR_LOCKOUT		7	/* legacy only; AIDL's 7 is VENDOR */
#define ERR_LOCKOUT_PERMANENT	9
#define ERR_VENDOR_BASE		1000
#define AIDL_ERR_VENDOR		7

/* fingerprint_acquired_info_t, legacy */
#define ACQ_DETECTED		6
#define ACQ_VENDOR_BASE		1000
/* AIDL AcquiredInfo, what the client reads */
#define AIDL_ACQ_UNKNOWN	0
#define AIDL_ACQ_INSUFFICIENT	3
#define AIDL_ACQ_VENDOR		7
#define AIDL_ACQ_START		8

#define GID			0
/*
 * OnePlus's HAL ends an enroll this long after it starts, touches or not
 * (cancelled, then timeout). A first enrollment of twenty touches can take
 * over a minute.
 */
#define ENROLL_TIMEOUT_S	600

/* --- configuration --- */

static const char *hal_path = "/vendor/lib64/hw/goodix.fod.sdm845.so";
static const char *store_path = "/data/vendor_de/0/fpdata";
static const char *socket_path = "/dev/socket/wildos-fp/bridge.sock";
static const char *touch_path;		/* --touch; found by name otherwise */
static const char *fp_sysfs = "/sys/devices/platform/fingerprint";
static const char *hbm_path;		/* --hbm: off unless given */
static const char *ui_state_path;	/* --ui-state: off unless given */
static const char *inhibit_dir;		/* --inhibit: off unless given */
/* An inhibit file counts while its mtime is this fresh (the shell touches
 * it every few seconds while the on-screen keyboard is up). */
#define INHIBIT_FRESH_S	15
/* The panel takes high brightness at its next frame or two; an idle panel
 * may refresh slowly. To be tuned on the phone. */
/*
 * Between the panel going bright and ui_ready: the desktop has this long to
 * see the finger in the state file and draw the white spot under it (the 6T
 * panel brightens as a whole; it has no circle of its own like the Pixel's).
 */
static int hbm_settle_ms = 200;
/* Uncalibrated: the 6T's circle as OnePlus draws it, about. */
static int32_t sensor_x = 540, sensor_y = 2005, sensor_r = 95;
static int32_t panel_w = 1080, panel_h = 2340;

/* Android 9's FingerprintService numbers. */
#define FAILS_TIMED		5
#define FAILS_PERMANENT		20
#define LOCKOUT_MS		30000
/* A capture the HAL gave up on with a vendor error is started again, up to
 * this many times in a row, before the operation ends with the error. */
#define VENDOR_RETRIES		10
/* LIST and DELETE answer within a moment; this long means they never will. */
#define QUERY_TIMEOUT_MS	5000

/* --- logging --- */

static void say(const char *format, ...)
{
	char line[512];
	va_list args;
	int n;

	va_start(args, format);
	n = vsnprintf(line, sizeof(line) - 1, format, args);
	va_end(args);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	line[n++] = '\n';
	(void)!write(2, line, n);
}

static int64_t now_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static bool write_sysfs(const char *path, const char *value)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);
	size_t n = strlen(value);
	bool ok = fd >= 0 && write(fd, value, n) == (ssize_t)n;

	if (!ok)
		say("%s <- %s: %s", path, value, strerror(errno));
	if (fd >= 0)
		close(fd);
	return ok;
}

static bool write_fp_sysfs(const char *name, const char *value)
{
	char path[256];

	snprintf(path, sizeof(path), "%s/%s", fp_sysfs, name);
	return write_sysfs(path, value);
}

/* --- HAL messages: the HAL's threads -> main loop --- */

struct event {
	int32_t type;
	int32_t code;		/* ERROR, ACQUIRED */
	uint32_t fid, remaining;
};

static int events[2];

static void notify(const fp_msg_t *m)
{
	struct event e = { .type = m->type };

	switch (m->type) {
	case MSG_ERROR:
		e.code = m->data.error;
		break;
	case MSG_ACQUIRED:
		e.code = m->data.acquired.acquired_info;
		break;
	case MSG_TEMPLATE_ENROLLING:
		e.fid = m->data.enroll.finger.fid;
		e.remaining = m->data.enroll.samples_remaining;
		break;
	case MSG_TEMPLATE_REMOVED:
		e.fid = m->data.removed.finger.fid;
		e.remaining = m->data.removed.remaining_templates;
		break;
	case MSG_AUTHENTICATED:
		/* the token unlocks keystore keys on Android; nothing here needs it */
		e.fid = m->data.authenticated.finger.fid;
		break;
	case MSG_TEMPLATE_ENUMERATING:
		e.fid = m->data.enumerated.finger.fid;
		e.remaining = m->data.enumerated.remaining_templates;
		break;
	default:
		say("HAL message %d ignored", m->type);
		return;
	}
	/* smaller than PIPE_BUF: atomic from any thread */
	(void)!write(events[1], &e, sizeof(e));
}

/* --- the HAL --- */

static struct fp_device *fp;

/*
 * The auth-token key. On a Keymaster 4 phone it exists only after keystore
 * has run the shared HMAC agreement at boot (getHmacSharingParameters from
 * every keymaster, then computeSharedHmac on each); until then the
 * fingerprint app cannot fetch it from keymaster and no token can be
 * checked. Qualcomm's keymaster and gatekeeper are one trusted app, so the
 * agreement has one participant, run here through the library's own
 * KeymasterHalDevice, without HIDL. Its layout is read from the library's
 * code: the vtable, the mode at offset 8 (1, as for gatekeeper) and a
 * KeymasterUtils for the trusted environment at offset 16.
 */
/* Qualcomm's hmac_sharing_params_t is 64 bytes, a 32-byte seed array and
 * the nonce (its compute_shared_hmac counts elements as bytes / 64), not
 * AOSP's blob and nonce. */
struct hmac_sharing_params {
	uint8_t seed[32];
	uint8_t nonce[32];
};
_Static_assert(sizeof(struct hmac_sharing_params) == 64, "QTI hmac_sharing_params_t");

/* A libc++ (std::__1) vector, which is three pointers. */
struct cxx_vector {
	void *begin, *end, *cap;
};

typedef void (*km_ctor_fn)(void *self, int level);
typedef int (*km_get_params_fn)(void *self, struct hmac_sharing_params *out);
typedef int (*km_compute_fn)(void *self, struct cxx_vector *params, struct cxx_vector *check);

static void km_share_hmac(void)
{
	static struct hmac_sharing_params params;
	struct cxx_vector v, check = { 0 };
	struct { void *vptr; int32_t mode; int32_t pad; void *km; } *dev;
	void *so = dlopen("libqtikeymaster4.so", RTLD_NOW);
	void *km_so = dlopen("libkeymasterdeviceutils.so", RTLD_NOW);
	km_get_params_fn get_params;
	km_compute_fn compute;
	km_ctor_fn km_ctor;
	uint8_t *vtable;
	int ret;

	if (!so || !km_so) {
		say("keymaster: %s", dlerror());
		return;
	}
	get_params = (km_get_params_fn)dlsym(so,
		"_ZN15keymasterdevice18KeymasterHalDevice27get_hmac_sharing_parametersEP21hmac_sharing_params_t");
	compute = (km_compute_fn)dlsym(so,
		"_ZN15keymasterdevice18KeymasterHalDevice19compute_shared_hmacENSt3__16vectorI21hmac_sharing_params_tNS1_9allocatorIS3_EEEERNS2_IhNS4_IhEEEE");
	vtable = dlsym(so, "_ZTVN15keymasterdevice18KeymasterHalDeviceE");
	km_ctor = (km_ctor_fn)dlsym(km_so,
		"_ZN14keymasterutils14KeymasterUtilsC1E26keymaster_security_level_t");
	if (!get_params || !compute || !vtable || !km_ctor) {
		say("keymaster: missing entry points");
		return;
	}
	dev = calloc(1, sizeof(*dev));
	if (!dev || !(dev->km = calloc(1, 0x10)))
		return;
	km_ctor(dev->km, 1);
	dev->vptr = vtable + 16;
	dev->mode = 1;

	ret = get_params(dev, &params);
	if (ret) {
		say("keymaster: getHmacSharingParameters %d", ret);
		return;
	}
	/* Passed by value, so through a temporary the caller owns; ours lives
	 * on the stack and the library never frees it. */
	v.begin = &params;
	v.end = &params + 1;
	v.cap = &params + 1;
	ret = compute(dev, &v, &check);
	say("keymaster: shared HMAC agreed: %d (check %zu bytes)", ret,
	    check.begin ? (size_t)((uint8_t *)check.end - (uint8_t *)check.begin) : 0);
}

static void open_hal(void)
{
	struct hw_device_t *dev = NULL;
	struct hw_module_t *mod;
	void *so;
	int ret;

	km_share_hmac();
	so = dlopen(hal_path, RTLD_NOW);

	if (!so) {
		say("dlopen %s: %s", hal_path, dlerror());
		exit(1);
	}
	mod = dlsym(so, "HMI");
	if (!mod || !mod->methods || !mod->methods->open) {
		say("%s: no HAL module", hal_path);
		exit(1);
	}
	say("module %s (%s), api %u.%u", mod->id, mod->name,
	    mod->module_api_version >> 8, mod->module_api_version & 0xff);
	ret = mod->methods->open(mod, NULL, &dev);
	if (ret || !dev) {
		say("open: %d", ret);
		exit(1);
	}
	fp = (struct fp_device *)dev;
	ret = fp->set_notify(fp, notify);
	if (ret) {
		say("set_notify: %d", ret);
		exit(1);
	}
	mkdir(store_path, 0700);
	ret = fp->set_active_group(fp, GID, store_path);
	if (ret) {
		say("set_active_group %s: %d", store_path, ret);
		exit(1);
	}
	say("HAL open, device version 0x%x, authenticator id 0x%llx", dev->version,
	    (unsigned long long)fp->get_authenticator_id(fp));
}

/*
 * The token enrollment needs: on Android, Gatekeeper's answer to the PIN for
 * the HAL's pre_enroll challenge, signed with the key the keymaster app
 * shares with the fingerprint app in TrustZone. Here Qualcomm's own
 * Gatekeeper library makes it, for a random secret of the bridge's own
 * (GK_DIR/secret), enrolled with Gatekeeper once; its password handle is
 * GK_DIR/handle. That secret is not the user's PIN: fprintd's polkit check is
 * what guards enrolling, as on the Pixel.
 *
 * The library's GatekeeperHalDevice is reached without HIDL: its enroll()
 * and verify() are exported, and the object is what HIDL_FETCH_IGatekeeper
 * builds (read from its code): 24 bytes, a KeymasterUtils for the trusted
 * environment (security level 1) at offset 8 and the mode 1 at offset 16.
 * KeymasterUtils talks to the keymaster app the bootloader already loaded.
 */
static const char *gk_lib = "/vendor/lib64/hw/android.hardware.gatekeeper@1.0-impl-qti.so";
static const char *gk_dir = "/data/vendor/wildos-fp-gk";

typedef int (*gk_enroll_fn)(void *self, uint32_t uid, const uint8_t *cur_handle,
			    uint32_t cur_handle_len, const uint8_t *cur_pw, uint32_t cur_pw_len,
			    const uint8_t *pw, uint32_t pw_len, uint8_t **handle,
			    uint32_t *handle_len);
typedef int (*gk_verify_fn)(void *self, uint32_t uid, uint64_t challenge,
			    const uint8_t *handle, uint32_t handle_len, const uint8_t *pw,
			    uint32_t pw_len, uint8_t **token, uint32_t *token_len,
			    bool *reenroll);

struct gk_device {
	void *vptr;
	void *km;
	int32_t mode;
	int32_t pad;
};

static struct gk_device *gk;
static gk_enroll_fn gk_enroll;
static gk_verify_fn gk_verify;

static bool gk_open(void)
{
	void *so, *km_so;
	km_ctor_fn km_ctor;

	if (gk)
		return true;
	so = dlopen(gk_lib, RTLD_NOW);
	km_so = dlopen("libkeymasterdeviceutils.so", RTLD_NOW);
	if (!so || !km_so) {
		say("gatekeeper: %s", dlerror());
		return false;
	}
	gk_enroll = (gk_enroll_fn)dlsym(so, "_ZN19GatekeeperHalDevice6enrollEjPKhjS1_jS1_jPPhPj");
	gk_verify = (gk_verify_fn)dlsym(so, "_ZN19GatekeeperHalDevice6verifyEjmPKhjS1_jPPhPjPb");
	km_ctor = (km_ctor_fn)dlsym(km_so,
		"_ZN14keymasterutils14KeymasterUtilsC1E26keymaster_security_level_t");
	if (!gk_enroll || !gk_verify || !km_ctor) {
		say("gatekeeper: missing entry points");
		return false;
	}
	gk = calloc(1, sizeof(*gk));
	gk->km = calloc(1, 0x10);
	if (!gk || !gk->km)
		return false;
	km_ctor(gk->km, 1);
	gk->mode = 1;
	return true;
}

static ssize_t read_file(const char *path, uint8_t *buf, size_t size)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0)
		return -1;
	n = read(fd, buf, size);
	close(fd);
	return n;
}

static bool write_file(const char *path, const uint8_t *buf, size_t len)
{
	char tmp[256];
	int fd;
	bool ok;

	snprintf(tmp, sizeof(tmp), "%s.new", path);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (fd < 0)
		return false;
	ok = write(fd, buf, len) == (ssize_t)len && fsync(fd) == 0;
	close(fd);
	return ok && rename(tmp, path) == 0;
}

static bool enroll_token(uint64_t challenge, hw_auth_token_t *hat)
{
	char secret_path[200], handle_path[200];
	uint8_t secret[32], handle[256], *out = NULL;
	uint32_t out_len = 0;
	ssize_t secret_len, handle_len;
	bool reenroll = false;
	int ret;

	memset(hat, 0, sizeof(*hat));
	if (!gk_open())
		return false;
	mkdir(gk_dir, 0700);
	snprintf(secret_path, sizeof(secret_path), "%s/secret", gk_dir);
	snprintf(handle_path, sizeof(handle_path), "%s/handle", gk_dir);

	secret_len = read_file(secret_path, secret, sizeof(secret));
	if (secret_len != sizeof(secret)) {
		int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);

		if (fd < 0 || read(fd, secret, sizeof(secret)) != sizeof(secret) ||
		    !write_file(secret_path, secret, sizeof(secret))) {
			say("gatekeeper: cannot make the secret");
			if (fd >= 0)
				close(fd);
			return false;
		}
		close(fd);
		unlink(handle_path);
	}

	handle_len = read_file(handle_path, handle, sizeof(handle));
	if (handle_len <= 0) {
		ret = gk_enroll(gk, 0, NULL, 0, NULL, 0, secret, sizeof(secret), &out, &out_len);
		if (ret || !out || !out_len || out_len > sizeof(handle)) {
			say("gatekeeper enroll: %d", ret);
			return false;
		}
		memcpy(handle, out, out_len);
		handle_len = out_len;
		if (!write_file(handle_path, handle, handle_len)) {
			say("gatekeeper: cannot keep the handle");
			return false;
		}
		say("gatekeeper: secret enrolled, handle %u bytes", out_len);
	}

	out = NULL;
	out_len = 0;
	ret = gk_verify(gk, 0, challenge, handle, handle_len, secret, sizeof(secret),
			&out, &out_len, &reenroll);
	if (ret || !out || out_len < sizeof(*hat)) {
		say("gatekeeper verify: %d, token %u bytes", ret, out_len);
		return false;
	}
	memcpy(hat, out, sizeof(*hat));
	say("gatekeeper: token for challenge 0x%llx%s", (unsigned long long)challenge,
	    reenroll ? " (asks to re-enroll)" : "");
	return true;
}

/* --- the client --- */

static int listen_fd = -1, client_fd = -1;
static char client_buf[256];
static size_t client_used;

/*
 * What the desktop is told beyond the operation (publish()): the last
 * acquired hint, the enrollment steps left and how the last operation ended,
 * with a counter that moves on every such event, so a repeated hint still
 * reads as new. Taken from the lines the client gets, so both always agree.
 */
static unsigned int ui_seq;
static int32_t ui_acquired, ui_remaining = -1, ui_error;
static char ui_last[16] = "none";

static void ui_note(const char *line)
{
	int32_t a, b;

	if (!strcmp(line, "FINGER NEEDED")) {	/* an ENROLL or AUTH started */
		ui_acquired = 0;
		ui_remaining = -1;
		ui_error = 0;
		strcpy(ui_last, "none");
	} else if (sscanf(line, "ACQUIRED %d %d", &a, &b) == 2) {
		ui_acquired = a;
	} else if (sscanf(line, "PROGRESS %d %d", &a, &b) == 2) {
		ui_remaining = b;
	} else if (!strncmp(line, "ENROLLED ", 9)) {
		strcpy(ui_last, "enrolled");
	} else if (!strncmp(line, "MATCH ", 6)) {
		strcpy(ui_last, "match");
	} else if (!strcmp(line, "NOMATCH")) {
		strcpy(ui_last, "nomatch");
	} else if (!strncmp(line, "LOCKOUT ", 8)) {
		strcpy(ui_last, "lockout");
	} else if (sscanf(line, "ERROR %d", &a) == 1) {
		ui_error = a;
		strcpy(ui_last, "error");
	} else {
		return;
	}
	ui_seq++;
}

static void publish(void);

static void reply(const char *format, ...)
{
	char line[256];
	va_list args;
	int n;

	va_start(args, format);
	n = vsnprintf(line, sizeof(line) - 1, format, args);
	va_end(args);
	if (n < 0)
		return;
	if (n > (int)sizeof(line) - 2)
		n = sizeof(line) - 2;
	say("-> %.*s", n, line);
	line[n] = '\0';
	ui_note(line);
	/* the state first: whoever hears the line reads the state to match */
	publish();
	line[n++] = '\n';
	if (client_fd >= 0 && send(client_fd, line, n, MSG_NOSIGNAL) != n) {
		close(client_fd);
		client_fd = -1;
	}
}

/* --- the touchscreen, the panel and the circle --- */

static int touch_fd = -1;
static int32_t touch_x = -1, touch_y = -1, touch_slot, touch_tracking = -1;
/* a contact that began while inhibited, or whose capture the HAL gave up
 * on: it never reaches the HAL again; the next touch does */
static int32_t ignored_tracking = -1;
/* A contact that has been on the sensor and is not lifted yet, captured or
 * not: published, so the desktop can keep a touch that unlocked the phone
 * from going on as a long press on the wallpaper. */
static bool sensor_contact;
static bool finger;		/* the HAL was told a finger is down */
static bool hbm_lit;

static void hbm(bool on)
{
	if (!hbm_path || hbm_lit == on)
		return;
	if (write_sysfs(hbm_path, on ? "1" : "0") || !on)
		hbm_lit = on;
}

/*
 * The HAL's view of a finger: touch (its netlink event), then the panel
 * bright at the sensor, then ui_ready. Lifting reverses it.
 */
static void pointer(bool down)
{
	/* first, so the state published with the line says so: the desktop
	 * draws the spot the sensor sees through while the panel settles */
	finger = down;
	if (down) {
		reply("FINGER DOWN");
		write_fp_sysfs("touch", "1");
		hbm(true);
		if (hbm_lit)
			usleep(hbm_settle_ms * 1000);
		write_fp_sysfs("ui_ready", "1");
	} else {
		write_fp_sysfs("ui_ready", "0");
		write_fp_sysfs("touch", "0");
		hbm(false);
		reply("FINGER UP");
	}
}

/*
 * The desktop's on-screen keyboard can cover the sensor (on the lock screen
 * a password is typed while the fingerprint conversation runs): its keys
 * there are not a finger on the sensor. While it is up the shell keeps a
 * file fresh in --inhibit DIR; touches that start then get no high
 * brightness and never reach the HAL, so no capture or failed attempt. A
 * file older than INHIBIT_FRESH_S is stale (a shell that died). Anyone who
 * can write DIR can only turn fingerprint captures off, never on: the PIN
 * still unlocks.
 */
static bool inhibited(void)
{
	static int64_t checked_at = -1000;
	static bool cached;
	int64_t now_check = now_ms();
	struct dirent *entry;
	struct stat st;
	time_t now;
	DIR *dir;

	if (!inhibit_dir)
		return false;
	if (now_check - checked_at < 250)
		return cached;
	checked_at = now_check;
	cached = false;
	dir = opendir(inhibit_dir);
	if (!dir)
		return false;
	now = time(NULL);
	while ((entry = readdir(dir))) {
		if (entry->d_name[0] == '.')
			continue;
		if (fstatat(dirfd(dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) ||
		    !S_ISREG(st.st_mode))
			continue;
		if (st.st_mtime <= now + INHIBIT_FRESH_S &&
		    now - st.st_mtime <= INHIBIT_FRESH_S) {
			cached = true;
			break;
		}
	}
	closedir(dir);
	return cached;
}

/* evdev, multitouch protocol B; slot 0's finger only. */
struct input_event_ {
	int64_t sec, usec;
	uint16_t type, code;
	int32_t value;
};

#define EV_SYN_			0
#define EV_ABS_			3
#define ABS_MT_SLOT_		0x2f
#define ABS_MT_POSITION_X_	0x35
#define ABS_MT_POSITION_Y_	0x36
#define ABS_MT_TRACKING_ID_	0x39

struct input_absinfo_ {
	int32_t value, minimum, maximum, fuzz, flat, resolution;
};
#define EVIOCGABS_(abs)		_IOR('E', 0x40 + (abs), struct input_absinfo_)
#define EVIOCGNAME_(len)	_IOC(_IOC_READ, 'E', 0x06, len)
#define EVIOCGBIT_(ev, len)	_IOC(_IOC_READ, 'E', 0x20 + (ev), len)

/*
 * The 6T's touchscreen is Synaptics (rmi4); its event number depends on
 * probe order, so it is looked for: by name first, else the first device
 * with multitouch positions.
 */
static int open_touchscreen(void)
{
	char path[64], name[128], fallback[64] = "";
	uint8_t abs_bits[(ABS_MT_TRACKING_ID_ + 8) / 8];
	struct dirent *entry;
	DIR *dir;
	int fd;

	if (touch_path)
		return open(touch_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	dir = opendir("/dev/input");
	if (!dir)
		return -1;
	while ((entry = readdir(dir))) {
		if (strncmp(entry->d_name, "event", 5))
			continue;
		snprintf(path, sizeof(path), "/dev/input/%s", entry->d_name);
		fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		memset(name, 0, sizeof(name));
		memset(abs_bits, 0, sizeof(abs_bits));
		ioctl(fd, EVIOCGNAME_(sizeof(name) - 1), name);
		ioctl(fd, EVIOCGBIT_(EV_ABS_, sizeof(abs_bits)), abs_bits);
		if (strcasestr(name, "synaptics")) {
			closedir(dir);
			say("touchscreen: %s (%s)", path, name);
			return fd;
		}
		if (!fallback[0] && abs_bits[ABS_MT_POSITION_X_ / 8] & (1 << (ABS_MT_POSITION_X_ % 8)))
			strcpy(fallback, path);
		close(fd);
	}
	closedir(dir);
	if (!fallback[0])
		return -1;
	say("touchscreen: %s (no Synaptics device, the first with multitouch)", fallback);
	return open(fallback, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
}

/*
 * A touchscreen may report finer than the panel's pixels, so positions are
 * scaled to the panel before they meet the sensor circle.
 */
static int32_t touch_max_x, touch_max_y;	/* 0: unknown, no scaling */

static void touch_range(void)
{
	struct input_absinfo_ info;

	if (!ioctl(touch_fd, EVIOCGABS_(ABS_MT_POSITION_X_), &info))
		touch_max_x = info.maximum;
	if (!ioctl(touch_fd, EVIOCGABS_(ABS_MT_POSITION_Y_), &info))
		touch_max_y = info.maximum;
	say("touchscreen range %d x %d for a %d x %d panel", touch_max_x + 1, touch_max_y + 1,
	    panel_w, panel_h);
}

static int32_t scale(int32_t v, int32_t max, int32_t panel)
{
	return max > 0 ? (int32_t)((int64_t)v * panel / (max + 1)) : v;
}

static void touch_events(bool capturing)
{
	struct input_event_ ev[32];
	ssize_t n = read(touch_fd, ev, sizeof(ev));

	for (ssize_t i = 0; i < n / (ssize_t)sizeof(*ev); i++) {
		if (ev[i].type == EV_ABS_) {
			if (ev[i].code == ABS_MT_SLOT_)
				touch_slot = ev[i].value;
			else if (touch_slot)
				continue;
			else if (ev[i].code == ABS_MT_POSITION_X_)
				touch_x = ev[i].value;
			else if (ev[i].code == ABS_MT_POSITION_Y_)
				touch_y = ev[i].value;
			else if (ev[i].code == ABS_MT_TRACKING_ID_)
				touch_tracking = ev[i].value;
		} else if (ev[i].type == EV_SYN_ && ev[i].code == 0) {
			int64_t dx = scale(touch_x, touch_max_x, panel_w) - sensor_x;
			int64_t dy = scale(touch_y, touch_max_y, panel_h) - sensor_y;
			int64_t r = sensor_r * 3 / 2;	/* some slack at the rim */
			bool inside = dx * dx + dy * dy <= r * r;
			bool on = capturing && touch_tracking >= 0 && inside;

			sensor_contact = touch_tracking >= 0 && (sensor_contact || inside);

			if (on && touch_tracking == ignored_tracking)
				on = false;
			if (on && !finger && inhibited()) {
				say("touch on the sensor ignored: the on-screen keyboard is up");
				ignored_tracking = touch_tracking;
				on = false;
			}
			if (on != finger)
				pointer(on);
		}
	}
}

/* --- lockout --- */

static int fails;
static int64_t locked_until;

/* 0: not locked; -1: until RESETLOCKOUT; else the ms left */
static int64_t lockout_left(void)
{
	int64_t left = locked_until - now_ms();

	if (fails >= FAILS_PERMANENT)
		return -1;
	return left > 0 ? left : 0;
}

static void count_failure(void)
{
	fails++;
	if (fails < FAILS_PERMANENT && fails % FAILS_TIMED == 0)
		locked_until = now_ms() + LOCKOUT_MS;
}

/* --- operations --- */

enum op { OP_NONE, OP_ENROLL, OP_AUTH, OP_LIST, OP_DELETE };
static enum op op;
static bool op_ending;		/* cancel sent, waiting for the HAL's end */
static bool ending_reply;	/* report the end as ERROR 5 (CANCEL asked) */
static int64_t op_ending_since, op_since;
static int vendor_retries;
static hw_auth_token_t enroll_hat;
static uint32_t delete_id;
static char list[200];
static size_t list_used;
static char pending[64];	/* a command that waits for op_ending */

static bool capturing(void)
{
	return (op == OP_ENROLL || op == OP_AUTH) && !op_ending;
}

/*
 * The desktop's view of the bridge (--ui-state): written whenever it
 * changes, as a whole new file renamed over the old one, so a reader never
 * sees half of it. World-readable: it holds nothing but the sensor's place
 * and whether a capture runs.
 */
static void publish(void)
{
	static char last[300];
	char line[300], tmp[300];
	const char *what = !capturing() ? "idle" : op == OP_ENROLL ? "enroll" : "auth";
	int fd, n;
	bool ok;

	if (!ui_state_path)
		return;
	n = snprintf(line, sizeof(line),
		     "{\"op\":\"%s\",\"finger\":%s,\"x\":%d,\"y\":%d,\"r\":%d,"
		     "\"w\":%d,\"h\":%d,\"seq\":%u,\"acquired\":%d,\"remaining\":%d,"
		     "\"error\":%d,\"last\":\"%s\",\"contact\":%s,\"spot\":\"draw\"}\n",
		     what, finger && capturing() ? "true" : "false",
		     sensor_x, sensor_y, sensor_r, panel_w, panel_h,
		     ui_seq, ui_acquired, ui_remaining, ui_error, ui_last,
		     sensor_contact ? "true" : "false");
	if (n < 0 || n >= (int)sizeof(line) || !strcmp(line, last))
		return;
	snprintf(tmp, sizeof(tmp), "%s.new", ui_state_path);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) {
		say("ui state: %s: %s", tmp, strerror(errno));
		ui_state_path = NULL;	/* say it once */
		return;
	}
	ok = !fchmod(fd, 0644) && write(fd, line, n) == n;
	ok = !close(fd) && ok;
	if (ok && !rename(tmp, ui_state_path))
		strcpy(last, line);
	else
		unlink(tmp);
}

static void op_done(void)
{
	if (finger)
		pointer(false);
	hbm(false);
	if (op == OP_ENROLL) {
		/* as FingerprintService: the challenge is single-use */
		int ret = fp->post_enroll(fp);

		if (ret)
			say("post_enroll: %d", ret);
	}
	op = OP_NONE;
	op_ending = false;
	ending_reply = false;
}

/* Cancel a capture; REPORT: answer ERROR 5 when it has ended. */
static void end_capture(bool report)
{
	int ret;

	if (op != OP_ENROLL && op != OP_AUTH)
		return;
	ending_reply = ending_reply || report;
	if (op_ending)
		return;
	ret = fp->cancel(fp);
	if (ret)
		say("cancel: %d", ret);
	op_ending = true;
	op_ending_since = now_ms();
}

static bool lockout_refuses(void)
{
	int64_t left = lockout_left();

	if (!left)
		return false;
	reply("LOCKOUT %lld", (long long)left);
	return true;
}

static void start_enroll(void)
{
	uint64_t challenge;
	int ret;

	if (lockout_refuses())
		return;
	challenge = fp->pre_enroll(fp);
	if (!enroll_token(challenge, &enroll_hat)) {
		fp->post_enroll(fp);
		reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		return;
	}
	ret = fp->enroll(fp, &enroll_hat, GID, ENROLL_TIMEOUT_S);
	if (ret) {
		say("enroll: %d%s", ret, ret == 1058 ? " (GF_ERROR_UNTRUSTED_ENROLL)" : "");
		fp->post_enroll(fp);
		reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		return;
	}
	op = OP_ENROLL;
	op_since = now_ms();
	vendor_retries = 0;
	reply("FINGER NEEDED");
}

static void start_auth(void)
{
	int ret;

	if (lockout_refuses())
		return;
	ret = fp->authenticate(fp, 0, GID);	/* operation 0: an unlock, no keystore op */
	if (ret) {
		say("authenticate: %d", ret);
		reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		return;
	}
	op = OP_AUTH;
	op_since = now_ms();
	vendor_retries = 0;
	reply("FINGER NEEDED");
}

/* The HAL gave up on this capture; the same operation goes on with a new one. */
static bool restart_capture(void)
{
	int ret = op == OP_ENROLL ? fp->enroll(fp, &enroll_hat, GID, ENROLL_TIMEOUT_S)
				  : fp->authenticate(fp, 0, GID);

	if (ret)
		say("%s again: %d", op == OP_ENROLL ? "enroll" : "authenticate", ret);
	return !ret;
}

static void command(const char *line)
{
	int32_t id;
	int ret;

	say("<- %s", line);
	if (!strcmp(line, "CANCEL")) {
		pending[0] = '\0';
		if (op == OP_ENROLL || op == OP_AUTH)
			end_capture(true);
		else if (op == OP_NONE)
			reply("ERROR %d", ERR_CANCELED);
		return;
	}
	if (op != OP_NONE) {
		if (op_ending && strlen(line) < sizeof(pending)) {
			strcpy(pending, line);	/* runs once the HAL has ended the last one */
			return;
		}
		reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		return;
	}
	if (!strcmp(line, "ENROLL")) {
		start_enroll();
	} else if (!strcmp(line, "AUTH")) {
		start_auth();
	} else if (!strcmp(line, "LIST")) {
		list_used = 0;
		list[0] = '\0';
		ret = fp->enumerate(fp);
		if (!ret) {
			op = OP_LIST;
			op_since = now_ms();
		} else {
			say("enumerate: %d", ret);
			reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		}
	} else if (sscanf(line, "DELETE %d", &id) == 1 && id > 0) {
		/* id > 0: fid 0 would remove every print */
		delete_id = (uint32_t)id;
		ret = fp->remove(fp, GID, delete_id);
		if (!ret) {
			op = OP_DELETE;
			op_since = now_ms();
		} else {
			say("remove: %d", ret);
			reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		}
	} else if (!strcmp(line, "RESETLOCKOUT")) {
		fails = 0;
		locked_until = 0;
		reply("OK");
	} else if (!strcmp(line, "STATUS")) {
		reply("READY %d %d %d", sensor_x, sensor_y, sensor_r);
		reply("OK");
	} else {
		reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
	}
}

static void acquired(int32_t info)
{
	if (info >= ACQ_VENDOR_BASE)
		reply("ACQUIRED %d %d", AIDL_ACQ_VENDOR, info - ACQ_VENDOR_BASE);
	else if (info >= 0 && info < ACQ_DETECTED)
		reply("ACQUIRED %d 0", info + 1);
	else if (info == ACQ_DETECTED)
		reply("ACQUIRED %d 0", AIDL_ACQ_START);
	else
		reply("ACQUIRED %d 0", AIDL_ACQ_UNKNOWN);
}

static void hal_error(int32_t code)
{
	say("HAL error %d", code);
	if (op == OP_NONE)
		return;
	if (op_ending) {
		/*
		 * A cancel we sent, whatever the HAL ended with. Only a client
		 * that asked for it waits for an answer; the others (a NOMATCH
		 * already sent, a client gone) would take one as the end of
		 * their next operation.
		 */
		if (ending_reply)
			reply("ERROR %d", ERR_CANCELED);
		op_done();
		return;
	}
	if ((op == OP_AUTH || op == OP_ENROLL) && (code == ERR_LOCKOUT || code == ERR_LOCKOUT_PERMANENT)) {
		reply("LOCKOUT %d", code == ERR_LOCKOUT ? LOCKOUT_MS : -1);
		op_done();
		return;
	}
	/*
	 * A vendor error ends the HAL's capture (on stock, keyguard listens
	 * again at once). The contact it came from is spent: the finger has to
	 * lift and touch again, as on stock.
	 */
	if ((op == OP_AUTH || op == OP_ENROLL) && code >= ERR_VENDOR_BASE &&
	    vendor_retries++ < VENDOR_RETRIES) {
		if (finger) {
			ignored_tracking = touch_tracking;
			pointer(false);
		}
		reply("ACQUIRED %d 0", AIDL_ACQ_INSUFFICIENT);
		if (restart_capture())
			return;
	}
	reply("ERROR %d", code >= ERR_VENDOR_BASE ? AIDL_ERR_VENDOR : code);
	op_done();
}

static void hal_event(const struct event *e)
{
	switch (e->type) {
	case MSG_ACQUIRED:
		if (capturing())
			acquired(e->code);
		return;
	case MSG_TEMPLATE_ENROLLING:
		if (op != OP_ENROLL)
			return;
		vendor_retries = 0;
		reply("PROGRESS %u %u", e->fid, e->remaining);
		if (e->remaining == 0) {
			reply("ENROLLED %u", e->fid);
			op_done();
		}
		return;
	case MSG_AUTHENTICATED:
		if (op != OP_AUTH)
			return;
		/*
		 * A match that lands after our cancel (the finger down as the
		 * client's wait ran out) ends the operation; the HAL's ERROR 5
		 * then comes with op NONE and is dropped. Answer the CANCEL
		 * here, or the client waits for it forever.
		 */
		if (e->fid) {
			fails = 0;
			locked_until = 0;
			if (!op_ending)
				reply("MATCH %u", e->fid);
			else if (ending_reply)
				reply("ERROR %d", ERR_CANCELED);
			op_done();
			return;
		}
		/* fid 0: a finger that matched nothing; the HAL would keep capturing */
		if (op_ending)
			return;
		count_failure();
		if (lockout_left())
			reply("LOCKOUT %lld", (long long)lockout_left());
		else
			reply("NOMATCH");
		end_capture(false);
		return;
	case MSG_ERROR:
		hal_error(e->code);
		return;
	case MSG_TEMPLATE_ENUMERATING:
		if (op != OP_LIST)
			return;
		/* no prints: one message, fid 0, none remaining */
		if (e->fid && list_used < sizeof(list) - 12)
			list_used += snprintf(list + list_used, sizeof(list) - list_used, " %u",
					      e->fid);
		if (e->remaining == 0) {
			reply("LIST%s", list);
			op_done();
		}
		return;
	case MSG_TEMPLATE_REMOVED:
		if (op != OP_DELETE)
			return;
		if (e->fid == delete_id)
			reply("DELETED %u", e->fid);
		else if (e->remaining == 0)
			reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
		else
			return;
		op_done();
		return;
	default:
		return;
	}
}

static void new_client(void)
{
	int fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);

	if (fd < 0)
		return;
	if (client_fd >= 0) {
		say("new client: dropping the old one");
		close(client_fd);
		end_capture(false);
		pending[0] = '\0';
	}
	client_fd = fd;
	client_used = 0;
	reply("READY %d %d %d", sensor_x, sensor_y, sensor_r);
}

static void client_input(void)
{
	ssize_t n = recv(client_fd, client_buf + client_used,
			 sizeof(client_buf) - 1 - client_used, 0);
	char *line, *nl;

	if (n <= 0) {
		close(client_fd);
		client_fd = -1;
		pending[0] = '\0';
		end_capture(false);
		return;
	}
	client_used += n;
	client_buf[client_used] = '\0';
	line = client_buf;
	while ((nl = strchr(line, '\n'))) {
		*nl = '\0';
		if (nl > line && nl[-1] == '\r')
			nl[-1] = '\0';
		if (*line)
			command(line);
		line = nl + 1;
	}
	client_used = strlen(line);
	memmove(client_buf, line, client_used);
	if (client_used == sizeof(client_buf) - 1)
		client_used = 0;	/* overlong line: drop it */
}

static int open_listener(void)
{
	struct sockaddr_un addr = { .sun_family = AF_UNIX };
	int fd;

	if (strlen(socket_path) >= sizeof(addr.sun_path))
		return -1;
	strcpy(addr.sun_path, socket_path);
	unlink(socket_path);
	fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return -1;
	umask(0077);
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) || chmod(socket_path, 0600) ||
	    listen(fd, 2)) {
		close(fd);
		return -1;
	}
	return fd;
}

static volatile sig_atomic_t stopping;

static void on_signal(int sig)
{
	stopping = sig;
}

/* A panel left in high brightness burns and heats: never exit with it on. */
static void shut_down(void)
{
	if (op == OP_ENROLL || op == OP_AUTH)
		fp->cancel(fp);
	if (finger) {
		write_fp_sysfs("ui_ready", "0");
		write_fp_sysfs("touch", "0");
	}
	if (hbm_path)
		write_sysfs(hbm_path, "0");
	unlink(socket_path);
}

static void usage(void)
{
	say("usage: fajita-fp-bridge [--hal SO] [--store DIR] [--socket PATH]\n"
	    "                        [--touch EVDEV] [--fp-sysfs DIR] [--hbm PATH]\n"
	    "                        [--settle MS] [--sensor X,Y,R] [--panel WxH]\n"
	    "                        [--ui-state PATH] [--inhibit DIR] [--gk-dir DIR]");
	exit(2);
}

int main(int argc, char **argv, char **envp)
{
	struct sigaction sa = { .sa_handler = on_signal };

	(void)envp;
	for (int i = 1; i < argc; i += 2) {
		const char *v = i + 1 < argc ? argv[i + 1] : NULL;

		if (!v)
			usage();
		if (!strcmp(argv[i], "--hal"))
			hal_path = v;
		else if (!strcmp(argv[i], "--store"))
			store_path = v;
		else if (!strcmp(argv[i], "--socket"))
			socket_path = v;
		else if (!strcmp(argv[i], "--touch"))
			touch_path = v;
		else if (!strcmp(argv[i], "--fp-sysfs"))
			fp_sysfs = v;
		else if (!strcmp(argv[i], "--hbm"))
			hbm_path = v;
		else if (!strcmp(argv[i], "--settle"))
			hbm_settle_ms = atoi(v);
		else if (!strcmp(argv[i], "--ui-state"))
			ui_state_path = v;
		else if (!strcmp(argv[i], "--inhibit"))
			inhibit_dir = v;
		else if (!strcmp(argv[i], "--gk-dir"))
			gk_dir = v;
		else if (!strcmp(argv[i], "--sensor")) {
			if (sscanf(v, "%d,%d,%d", &sensor_x, &sensor_y, &sensor_r) != 3 ||
			    sensor_x < 0 || sensor_y < 0 || sensor_r < 10)
				usage();
		} else if (!strcmp(argv[i], "--panel")) {
			if (sscanf(v, "%dx%d", &panel_w, &panel_h) != 2 ||
			    panel_w < 100 || panel_h < 100)
				usage();
		} else
			usage();
	}
	if (hbm_settle_ms < 0)
		hbm_settle_ms = 0;
	signal(SIGPIPE, SIG_IGN);
	/* no SA_RESTART: the signal wakes poll() and the loop shuts down */
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);

	if (pipe2(events, O_CLOEXEC)) {
		say("pipe: %s", strerror(errno));
		return 1;
	}
	open_hal();
	say("sensor at (%d, %d), radius %d, on a %d x %d panel; high brightness: %s",
	    sensor_x, sensor_y, sensor_r, panel_w, panel_h, hbm_path ? hbm_path : "none");

	touch_fd = open_touchscreen();
	if (touch_fd < 0)
		say("no touchscreen (%s): captures will not start",
		    touch_path ? touch_path : "none found in /dev/input");
	else
		touch_range();
	listen_fd = open_listener();
	if (listen_fd < 0) {
		say("cannot listen on %s: %s", socket_path, strerror(errno));
		return 1;
	}
	say("ready on %s", socket_path);
	publish();

	while (!stopping) {
		struct pollfd fds[4] = {
			{ events[0], POLLIN, 0 }, { listen_fd, POLLIN, 0 },
			{ client_fd, POLLIN, 0 }, { touch_fd, POLLIN, 0 },
		};
		struct event e;

		if (poll(fds, 4, 500) < 0 && errno != EINTR)
			break;
		if (stopping)
			break;
		if (fds[0].revents & POLLIN && read(events[0], &e, sizeof(e)) == sizeof(e))
			hal_event(&e);
		if (fds[3].revents & POLLIN)
			touch_events(capturing());
		if (fds[1].revents & POLLIN)
			new_client();
		if (client_fd >= 0 && fds[2].revents & (POLLIN | POLLHUP | POLLERR))
			client_input();
		/* a cancel the HAL never answered */
		if (op_ending && now_ms() - op_ending_since > 3000) {
			say("no answer to cancel");
			if (ending_reply)
				reply("ERROR %d", ERR_CANCELED);
			op_done();
		}
		if ((op == OP_LIST || op == OP_DELETE) && now_ms() - op_since > QUERY_TIMEOUT_MS) {
			say("no answer to %s", op == OP_LIST ? "enumerate" : "remove");
			reply("ERROR %d", ERR_UNABLE_TO_PROCESS);
			op_done();
		}
		if (op == OP_NONE && pending[0]) {
			char line[sizeof(pending)];

			strcpy(line, pending);
			pending[0] = '\0';
			command(line);
		}
		publish();
	}
	say("stopping (signal %d)", (int)stopping);
	shut_down();
	return 0;
}
