/* Starts a QSEE app through the phone's own libQSEEComAPI.so, then shuts it
 * down: the vendor library's whole start path against wildos-qsee.
 *   qsee-vendor-test /vendor/firmware_mnt/image gfp9508 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

struct QSEECom_handle {
	unsigned char *ion_sbuffer;
};

typedef int (*start_fn)(struct QSEECom_handle **, const char *, const char *, uint32_t);
typedef int (*stop_fn)(struct QSEECom_handle **);

int main(int argc, char **argv)
{
	struct QSEECom_handle *h = NULL;
	void *lib;
	start_fn start;
	stop_fn stop;
	int ret;

	if (argc < 3)
		return 2;
	lib = dlopen("libQSEEComAPI.so", RTLD_NOW);
	if (!lib) {
		printf("dlopen: %s\n", dlerror());
		return 1;
	}
	start = (start_fn)dlsym(lib, "QSEECom_start_app");
	stop = (stop_fn)dlsym(lib, "QSEECom_shutdown_app");
	ret = start(&h, argv[1], argv[2], 64 * 1024);
	printf("QSEECom_start_app(%s, %s): %d, handle %p, shared buffer %p\n",
	       argv[1], argv[2], ret, (void *)h, h ? (void *)h->ion_sbuffer : NULL);
	if (ret)
		return 1;
	ret = stop(&h);
	printf("QSEECom_shutdown_app: %d\n", ret);
	return ret ? 1 : 0;
}
