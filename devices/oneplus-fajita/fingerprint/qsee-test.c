/* Drives /dev/ion and /dev/qseecom the way libQSEEComAPI does to start an
 * app: ION alloc, map, mmap, image in, LOAD_APP, SET_MEM_PARAM, query,
 * UNLOAD. Bring-up test for wildos-qsee, run as root on the phone.
 *   qsee-test /lib/firmware/updates/qcom/sdm845/oneplus6/qsee gfp9508 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

struct ion_allocation_data { uint64_t len, align; uint32_t heap_id_mask, flags; int32_t handle; };
struct ion_fd_data { int32_t handle, fd; };
struct ion_handle_data { int32_t handle; };
#define ION_IOC_ALLOC _IOWR('I', 0, struct ion_allocation_data)
#define ION_IOC_FREE _IOWR('I', 1, struct ion_handle_data)
#define ION_IOC_MAP _IOWR('I', 2, struct ion_fd_data)

struct load_req { uint32_t mdt_len, img_len; int32_t fd; char name[64]; uint32_t arch, app_id; };
struct mem_req { int32_t fd; void *base; uint32_t len; };
struct ver_req { unsigned int v; };
struct query_req { char name[64]; uint32_t app_id, arch; };
#define Q_LOAD _IOWR(0x97, 7, struct load_req)
#define Q_MEM _IOWR(0x97, 8, struct mem_req)
#define Q_UNLOAD _IO(0x97, 9)
#define Q_VER _IOWR(0x97, 10, struct ver_req)
#define Q_QUERY _IOWR(0x97, 15, struct query_req)

static int ion_buf(int ion, size_t len, int *handle, void **map)
{
	struct ion_allocation_data a = { .len = len, .align = 4096, .heap_id_mask = 1u << 27 };
	struct ion_fd_data f;

	if (ioctl(ion, ION_IOC_ALLOC, &a)) { perror("ION_IOC_ALLOC"); return -1; }
	f.handle = a.handle;
	if (ioctl(ion, ION_IOC_MAP, &f)) { perror("ION_IOC_MAP"); return -1; }
	*handle = a.handle;
	*map = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, f.fd, 0);
	if (*map == MAP_FAILED) { perror("mmap"); return -1; }
	return f.fd;
}

static long fsize(const char *p)
{
	FILE *f = fopen(p, "rb");
	long n;

	if (!f) return -1;
	fseek(f, 0, SEEK_END); n = ftell(f); fclose(f);
	return n;
}

int main(int argc, char **argv)
{
	const char *dir = argv[1], *name = argv[2];
	char path[256];
	size_t total = 0, mdt;
	int ion, q, imgfd, sbfd, h1, h2, i, nseg;
	unsigned char *img, *sb, *p;
	struct ver_req v;
	struct query_req qr = {};
	struct load_req lr = {};
	struct mem_req mr;

	if (argc < 3) return 2;
	snprintf(path, sizeof(path), "%s/%s.mdt", dir, name);
	mdt = fsize(path);
	total = mdt;
	for (nseg = 0;; nseg++) {
		long n;

		snprintf(path, sizeof(path), "%s/%s.b%02d", dir, name, nseg);
		n = fsize(path);
		if (n < 0) break;
		total += n;
	}
	printf("%s: mdt %zu, %d segments, %zu bytes\n", name, mdt, nseg, total);

	ion = open("/dev/ion", O_RDWR);
	q = open("/dev/qseecom", O_RDWR);
	if (ion < 0 || q < 0) { perror("open"); return 1; }
	if (ioctl(q, Q_VER, &v)) perror("VERSION"); else printf("QSEOS version 0x%x\n", v.v);

	strcpy(qr.name, name);
	printf("query before load: %d (%s)\n", ioctl(q, Q_QUERY, &qr), strerror(errno));

	imgfd = ion_buf(ion, (total + 4095) & ~4095ul, &h1, (void **)&img);
	if (imgfd < 0) return 1;
	p = img;
	for (i = -1; i < nseg; i++) {
		FILE *f;
		long n;

		if (i < 0) snprintf(path, sizeof(path), "%s/%s.mdt", dir, name);
		else snprintf(path, sizeof(path), "%s/%s.b%02d", dir, name, i);
		f = fopen(path, "rb");
		n = fsize(path);
		if (fread(p, 1, n, f) != (size_t)n) { perror("read"); return 1; }
		fclose(f);
		p += n;
	}
	lr.mdt_len = mdt; lr.img_len = total; lr.fd = imgfd;
	strcpy(lr.name, name);
	if (ioctl(q, Q_LOAD, &lr)) { perror("LOAD_APP"); return 1; }
	printf("loaded %s as app %u\n", name, lr.app_id);

	sbfd = ion_buf(ion, 64 * 1024, &h2, (void **)&sb);
	mr.fd = sbfd; mr.base = sb; mr.len = 64 * 1024;
	printf("set mem param: %d\n", ioctl(q, Q_MEM, &mr));

	{
		int q2 = open("/dev/qseecom", O_RDWR);
		struct query_req qr2 = {};

		strcpy(qr2.name, name);
		printf("query from a second client: %d (%s), app %u\n",
		       ioctl(q2, Q_QUERY, &qr2), strerror(errno), qr2.app_id);
		close(q2);
	}
	printf("unload: %d\n", ioctl(q, Q_UNLOAD));
	close(q);
	close(ion);
	return 0;
}
