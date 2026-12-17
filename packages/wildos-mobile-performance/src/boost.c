// Touch boost. schedutil raises the clock only after the load shows up,
// which costs the first frames of a scroll or a swipe their deadline. Android
// answers that with an input boost; this is the same idea: while a finger is
// on the screen, and for boost_ms after it lifts, the foreground app, the
// shell and the compositor get a utilisation floor (uclamp.min) or, on
// kernels without group uclamp, the CPU clusters get a frequency floor.
//
// Only the timing of input events is used. Their contents are read and
// dropped; nothing is logged or kept.
#include "perfd.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BITS(n) (((n) + 8 * sizeof(unsigned long) - 1) / (8 * sizeof(unsigned long)))
#define TEST(bit, array) ((array[(bit) / (8 * sizeof(unsigned long))] >> ((bit) % (8 * sizeof(unsigned long)))) & 1)

#define MAX_POLICIES 16
static char saved_min[MAX_POLICIES][32];

static bool is_touch(int fd)
{
    unsigned long ev[BITS(EV_MAX + 1)] = {0}, abs[BITS(ABS_MAX + 1)] = {0}, key[BITS(KEY_MAX + 1)] = {0};
    if (ioctl(fd, EVIOCGBIT(0, sizeof ev), ev) < 0 || !TEST(EV_ABS, ev))
        return false;
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof key), key);
    // Touchscreens report multitouch positions; the VM's tablet reports
    // absolute X with a left button, and counts as one for testing.
    if (TEST(ABS_MT_POSITION_X, abs))
        return true;
    return TEST(ABS_X, abs) && (TEST(BTN_TOUCH, key) || TEST(BTN_LEFT, key));
}

static void open_device(int epfd, const char *name)
{
    if (strncmp(name, "event", 5))
        return;
    char path[64];
    snprintf(path, sizeof path, "/dev/input/%s", name);
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return;
    if (!is_touch(fd)) {
        close(fd);
        return;
    }
    struct epoll_event e = {.events = EPOLLIN, .data.u64 = 1000 + (uint64_t)fd};
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &e) == 0)
        log_info("touch boost on %s", path);
    else
        close(fd);
}

void boost_open_all(int epfd)
{
    DIR *d = opendir("/dev/input");
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d)))
        open_device(epfd, e->d_name);
    closedir(d);
}

void boost_device_added(int epfd, const char *name)
{
    // udev sets the node's permissions just after it appears.
    usleep(50000);
    open_device(epfd, name);
}

bool boost_handle(int fd)
{
    struct input_event evs[64];
    bool any = false;
    for (;;) {
        ssize_t n = read(fd, evs, sizeof evs);
        if (n <= 0) {
            // An unplugged device reads ENODEV; closing it also drops it
            // from the epoll set.
            if (n == 0 || errno != EAGAIN)
                close(fd);
            break;
        }
        any = true;
    }
    return any;
}

// boost_freq entries are "policyN:kHz", set per device in its
// performance.conf, since good floors depend on the SoC's clusters.
void boost_cpufreq(bool on)
{
    if (have_uclamp)
        return;
    for (int i = 0; i < cfg.n_boost_freq && i < MAX_POLICIES; i++) {
        char policy[32];
        unsigned khz;
        if (sscanf(cfg.boost_freq[i], "%31[^:]:%u", policy, &khz) != 2)
            continue;
        char path[128];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpufreq/%s/scaling_min_freq", policy);
        if (on) {
            if (read_file(path, saved_min[i], sizeof saved_min[i]) < 0)
                continue;
            char v[32];
            snprintf(v, sizeof v, "%u", khz);
            write_file(path, v);
        } else if (*saved_min[i]) {
            write_file(path, saved_min[i]);
        }
    }
}
