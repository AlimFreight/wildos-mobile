// Low memory: close background apps before the phone stalls, the way
// Android's lmkd does, and keep the shell's and compositor's code in RAM,
// the way Android's PinnerService does.
#include "perfd.h"

#include <fcntl.h>
#include <glob.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

static int psi_fd = -1;
static int64_t last_kill;

long meminfo(const char *key)
{
    char buf[4096];
    if (read_file("/proc/meminfo", buf, sizeof buf) < 0)
        return -1;
    char *p = strstr(buf, key);
    return p ? atol(p + strlen(key)) : -1;
}

// A kernel PSI trigger: the kernel wakes us only when tasks have stalled on
// memory for psi_stall_ms within a second, so there is no polling at all
// while memory is fine.
int psi_open(void)
{
    psi_fd = open("/proc/pressure/memory", O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (psi_fd < 0) {
        log_warn("no memory pressure information (CONFIG_PSI); low memory is left to the kernel");
        return -1;
    }
    char trigger[64];
    snprintf(trigger, sizeof trigger, "some %d 1000000", cfg.psi_stall_ms * 1000);
    if (write(psi_fd, trigger, strlen(trigger) + 1) < 0) {
        log_warn("memory pressure trigger refused: %m");
        close(psi_fd);
        psi_fd = -1;
    }
    return psi_fd;
}

static double full_avg10(void)
{
    char buf[256];
    if (read_file("/proc/pressure/memory", buf, sizeof buf) < 0)
        return 0;
    char *p = strstr(buf, "full avg10=");
    return p ? atof(p + 11) : 0;
}

// A stall alone is not reason enough: page cache being reclaimed stalls
// too. An app is closed only when memory is actually short, or zram is
// nearly full, or the whole phone is stalling.
void psi_handle(void)
{
    int64_t now = now_ms();
    if (now - last_kill < cfg.kill_interval_ms)
        return;
    long total = meminfo("MemTotal:"), avail = meminfo("MemAvailable:");
    long swap_total = meminfo("SwapTotal:"), swap_free = meminfo("SwapFree:");
    if (total <= 0)
        return;
    double full = full_avg10();
    const char *why = NULL;
    char reason[96];
    if (avail * 100 < total * cfg.kill_available_pct) {
        snprintf(reason, sizeof reason, "%ld MiB available", avail / 1024);
        why = reason;
    } else if (swap_total > 0 && swap_free * 100 < swap_total * cfg.kill_swap_free_pct) {
        snprintf(reason, sizeof reason, "compressed memory %ld%% full", 100 - swap_free * 100 / swap_total);
        why = reason;
    } else if (full >= cfg.kill_full_avg10) {
        snprintf(reason, sizeof reason, "phone stalled %.0f%% of the last 10 s", full);
        why = reason;
    }
    if (!why)
        return;
    struct app *victim = apps_victim();
    if (!victim) {
        log_warn("memory is short (%s) and no background app is left to close", why);
        return;
    }
    apps_kill(victim, why);
    last_kill = now;
}

void idle_priority(void)
{
    // Idle I/O class and SCHED_IDLE: this work only uses the disk and the
    // CPU when nothing else wants them.
    syscall(SYS_ioprio_set, 1, 0, 3 << 13);
    struct sched_param param = {0};
    sched_setscheduler(0, SCHED_IDLE, &param);
}

// Runs in a child that keeps the pinned pages locked for as long as it
// lives; the main loop never waits on the reads.
void pin_start(void)
{
    if (cfg.n_pin == 0)
        return;
    long total = meminfo("MemTotal:");
    if (total < (long)cfg.pin_min_ram_mb * 1024) {
        log_info("not pinning: %ld MiB of RAM is below pin_min_ram_mb", total / 1024);
        return;
    }
    pid_t pid = fork();
    if (pid != 0)
        return;
    sigset_t all;
    sigfillset(&all);
    sigprocmask(SIG_UNBLOCK, &all, NULL);
    prctl(PR_SET_NAME, "perfd-pinner");
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    idle_priority();
    long budget = (long)cfg.pin_budget_mb * 1024 * 1024, used = 0;
    int files = 0;
    // Globs match a library under both its soname link and its real name.
    ino_t seen[256];
    int n_seen = 0;
    for (int i = 0; i < cfg.n_pin; i++) {
        glob_t g;
        if (glob(cfg.pin[i], 0, NULL, &g) != 0)
            continue;
        for (size_t j = 0; j < g.gl_pathc; j++) {
            int fd = open(g.gl_pathv[j], O_RDONLY | O_CLOEXEC);
            struct stat st;
            if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || used + st.st_size > budget) {
                if (fd >= 0)
                    close(fd);
                continue;
            }
            bool dup = false;
            for (int k = 0; k < n_seen && !dup; k++)
                dup = seen[k] == st.st_ino;
            if (dup || n_seen == 256) {
                close(fd);
                continue;
            }
            seen[n_seen++] = st.st_ino;
            void *map = mmap(NULL, st.st_size, PROT_READ, MAP_SHARED, fd, 0);
            close(fd);
            if (map == MAP_FAILED)
                continue;
            if (mlock(map, st.st_size) == 0) {
                used += st.st_size;
                files++;
            } else {
                munmap(map, st.st_size);
            }
        }
        globfree(&g);
    }
    log_info("pinned %d files, %ld MiB, for the shell and compositor", files, used / (1024 * 1024));
    for (;;)
        pause();
}
