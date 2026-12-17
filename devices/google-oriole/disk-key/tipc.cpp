/*
 * The phone's transport for km-seal: one Trusty IPC channel per command,
 * opened the way tipc-probe and libtrusty's tipc_connect do.
 */
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <ipc/keymaster_ipc.h>

#include "km-seal.h"

/* From the trusty driver's uapi (linux/trusty/ipc.h), as in tipc-probe.c. */
#define TIPC_IOC_CONNECT _IOW('r', 0x80, char *)

static const char kKeymasterPort[] = KEYMASTER_PORT;

int km_open_channel(const char *dev)
{
    int fd = open(dev, O_RDWR | O_CLOEXEC);

    if (fd < 0)
        return -errno;
    if (ioctl(fd, TIPC_IOC_CONNECT, kKeymasterPort) < 0) {
        int err = -errno;

        close(fd);
        return err;
    }
    return fd;
}

int main(int argc, char **argv)
{
    return km_seal_main(argc, argv);
}
