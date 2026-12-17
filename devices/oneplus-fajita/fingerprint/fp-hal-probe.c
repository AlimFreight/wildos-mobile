/* Opens OnePlus's legacy fingerprint HAL module as Android 11's
 * android.hardware.biometrics.fingerprint@2.1-service does, prints every
 * notification, and runs one operation, to learn how the module behaves on
 * Wild OS before the bridge is written around it. NDK, API 30, run in the
 * chroot:
 *   fp-hal-probe /vendor/lib64/hw/goodix.fod.sdm845.so enum|auth|enroll [seconds]
 * The structures are libhardware's hardware.h and fingerprint.h (LP64). */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

typedef struct __attribute__((packed)) {
	uint8_t version;
	uint64_t challenge;
	uint64_t user_id;
	uint64_t authenticator_id;
	uint32_t authenticator_type;
	uint64_t timestamp;
	uint8_t hmac[32];
} hw_auth_token_t;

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
	int (*enroll)(struct fp_device *dev, const hw_auth_token_t *hat, uint32_t gid, uint32_t timeout_sec);
	int (*post_enroll)(struct fp_device *dev);
	uint64_t (*get_authenticator_id)(struct fp_device *dev);
	int (*cancel)(struct fp_device *dev);
	int (*enumerate)(struct fp_device *dev);
	int (*remove)(struct fp_device *dev, uint32_t gid, uint32_t fid);
	int (*set_active_group)(struct fp_device *dev, uint32_t gid, const char *store_path);
	int (*authenticate)(struct fp_device *dev, uint64_t operation_id, uint32_t gid);
	void *reserved[4];
};

static void notify(const fp_msg_t *m)
{
	switch (m->type) {
	case -1: printf("ERROR %d\n", m->data.error); break;
	case 1: printf("ACQUIRED %d\n", m->data.acquired.acquired_info); break;
	case 3: printf("ENROLLING fid %u remaining %u\n", m->data.enroll.finger.fid,
		       m->data.enroll.samples_remaining); break;
	case 4: printf("REMOVED fid %u\n", m->data.removed.finger.fid); break;
	case 5: printf("AUTHENTICATED fid %u\n", m->data.authenticated.finger.fid); break;
	case 6: printf("ENUMERATED fid %u remaining %u\n", m->data.enumerated.finger.fid,
		       m->data.enumerated.remaining_templates); break;
	default: printf("MSG type %d\n", m->type);
	}
	fflush(stdout);
}

int main(int argc, char **argv)
{
	struct hw_module_t *mod;
	struct hw_device_t *dev = NULL;
	struct fp_device *fp;
	const char *op = argc > 2 ? argv[2] : "enum";
	int secs = argc > 3 ? atoi(argv[3]) : 15;
	void *so;
	int ret;

	if (argc < 2)
		return 2;
	so = dlopen(argv[1], RTLD_NOW);
	if (!so) { printf("dlopen: %s\n", dlerror()); return 1; }
	mod = dlsym(so, "HMI");
	if (!mod) { printf("no HMI\n"); return 1; }
	printf("module %s (%s), api %u.%u\n", mod->id, mod->name,
	       mod->module_api_version >> 8, mod->module_api_version & 0xff);
	fflush(stdout);
	ret = mod->methods->open(mod, NULL, &dev);
	printf("open: %d, device version 0x%x\n", ret, dev ? dev->version : 0);
	fflush(stdout);
	if (ret || !dev)
		return 1;
	fp = (struct fp_device *)dev;
	printf("set_notify: %d\n", fp->set_notify(fp, notify));
	printf("set_active_group: %d\n", fp->set_active_group(fp, 0, "/data/vendor_de/0/fpdata"));
	printf("authenticator id: 0x%llx\n", (unsigned long long)fp->get_authenticator_id(fp));
	fflush(stdout);

	if (!strcmp(op, "enum")) {
		printf("enumerate: %d\n", fp->enumerate(fp));
	} else if (!strcmp(op, "auth")) {
		printf("authenticate: %d\n", fp->authenticate(fp, 0, 0));
	} else if (!strcmp(op, "enroll")) {
		hw_auth_token_t hat = { .version = 0, .challenge = fp->pre_enroll(fp) };

		printf("enroll (challenge 0x%llx, no valid token): %d\n",
		       (unsigned long long)hat.challenge, fp->enroll(fp, &hat, 0, 60));
	}
	fflush(stdout);
	sleep(secs);
	printf("cancel: %d\n", fp->cancel(fp));
	fflush(stdout);
	sleep(1);
	dev->close(dev);
	return 0;
}
