// App preloading, after the desktop's wildos-launch preload: record which
// parts of which files an app actually reads to start, and after the next
// boot read those parts into the page cache at idle priority, so the first
// start of the day is as quick as the second.
//
// What is kept: per app id, how often it was opened and the file ranges it
// had in memory three seconds after it came to the front. It stays in
// /var/lib/wildos-perfd (root only) and never leaves the phone.
#include "perfd.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define STORE "/var/lib/wildos-perfd/apps"
#define CHUNK (256 * 1024L)
#define MAX_FILES 400
#define MAX_PER_APP (128L * 1024 * 1024)

static bool skipped(const char *path)
{
    static const char *const prefixes[] = {"/dev/", "/proc/", "/sys/", "/run/", "/tmp/", "/memfd:",
                                           "/SYSV", "/var/tmp/", "/home/"};
    for (size_t i = 0; i < sizeof prefixes / sizeof prefixes[0]; i++)
        if (!strncmp(path, prefixes[i], strlen(prefixes[i])))
            return true;
    return strstr(path, " (deleted)") != NULL;
}

static bool safe_id(const char *id)
{
    if (!*id || *id == '.')
        return false;
    for (const char *p = id; *p; p++)
        if (!(('a' <= *p && *p <= 'z') || ('A' <= *p && *p <= 'Z') || ('0' <= *p && *p <= '9') || *p == '.'
              || *p == '-' || *p == '_'))
            return false;
    return true;
}

// Which 256 KiB chunks of the file have a page in memory.
static long resident(int fd, off_t size, unsigned char *chunks, long max)
{
    long n = (size + CHUNK - 1) / CHUNK;
    if (n > max)
        n = max;
    memset(chunks, 0, n);
    if (size <= 0)
        return 0;
    void *map = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED)
        return 0;
    long page = sysconf(_SC_PAGESIZE);
    size_t pages = (size + page - 1) / page;
    unsigned char *vec = malloc(pages);
    if (vec && mincore(map, size, vec) == 0)
        for (size_t i = 0; i < pages; i++)
            if ((vec[i] & 1) && (long)(i * page / CHUNK) < n)
                chunks[i * page / CHUNK] = 1;
    free(vec);
    munmap(map, size);
    return n;
}

static int read_uses(const char *file)
{
    FILE *f = fopen(file, "re");
    int uses = 0;
    if (f) {
        if (fscanf(f, "uses %d", &uses) != 1)
            uses = 0;
        fclose(f);
    }
    return uses;
}

void preload_sample(const struct app *a)
{
    if (!safe_id(a->id))
        return;
    // Reading the maps and residency of a few hundred files takes tens of
    // milliseconds; the main loop must not wait for it.
    if (fork() != 0)
        return;
    sigset_t all;
    sigfillset(&all);
    sigprocmask(SIG_UNBLOCK, &all, NULL);
    idle_priority();
    char procs[640];
    snprintf(procs, sizeof procs, "%s/cgroup.procs", a->path);
    FILE *pf = fopen(procs, "re");
    if (!pf)
        _exit(0);
    static char paths[MAX_FILES][384];
    int n_paths = 0, pid, n_pids = 0;
    while (fscanf(pf, "%d", &pid) == 1 && n_pids++ < 8) {
        char maps[64], line[1024];
        snprintf(maps, sizeof maps, "/proc/%d/maps", pid);
        FILE *mf = fopen(maps, "re");
        if (!mf)
            continue;
        while (fgets(line, sizeof line, mf) && n_paths < MAX_FILES) {
            char *slash = strstr(line, " /");
            if (!slash)
                continue;
            char *path = slash + 1;
            path[strcspn(path, "\n")] = 0;
            if (skipped(path))
                continue;
            bool seen = false;
            for (int i = 0; i < n_paths && !seen; i++)
                seen = !strcmp(paths[i], path);
            if (!seen)
                snprintf(paths[n_paths++], sizeof paths[0], "%s", path);
        }
        fclose(mf);
    }
    fclose(pf);

    mkdir("/var/lib/wildos-perfd", 0700);
    mkdir(STORE, 0700);
    char file[512], tmp[520];
    snprintf(file, sizeof file, "%s/%s", STORE, a->id);
    snprintf(tmp, sizeof tmp, "%s.new", file);
    int uses = read_uses(file) + 1;
    FILE *out = fopen(tmp, "we");
    if (!out)
        _exit(0);
    fprintf(out, "uses %d\n", uses);
    static unsigned char chunks[MAX_PER_APP / CHUNK];
    long total = 0;
    for (int i = 0; i < n_paths && total < MAX_PER_APP; i++) {
        int fd = open(paths[i], O_RDONLY | O_CLOEXEC | O_NOATIME);
        if (fd < 0 && errno == EPERM)
            fd = open(paths[i], O_RDONLY | O_CLOEXEC);
        struct stat st;
        if (fd < 0)
            continue;
        if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
            close(fd);
            continue;
        }
        long n = resident(fd, st.st_size, chunks, sizeof chunks);
        close(fd);
        for (long c = 0; c < n;) {
            if (!chunks[c]) {
                c++;
                continue;
            }
            long e = c;
            while (e < n && chunks[e])
                e++;
            fprintf(out, "f %ld %ld %s\n", c, e - c, paths[i]);
            total += (e - c) * CHUNK;
            c = e;
        }
    }
    if (fclose(out) == 0)
        rename(tmp, file);
    _exit(0);
}

static double pressure_some10(void)
{
    char buf[256];
    if (read_file("/proc/pressure/memory", buf, sizeof buf) < 0)
        return 0;
    char *p = strstr(buf, "some avg10=");
    return p ? atof(p + 11) : 0;
}

static double loadavg(void)
{
    char buf[128];
    return read_file("/proc/loadavg", buf, sizeof buf) < 0 ? 0 : atof(buf);
}

static long read_range(int fd, off_t size, long first, long count, long budget, long *cached)
{
    static unsigned char chunks[MAX_PER_APP / CHUNK];
    static char buf[CHUNK];
    long n = resident(fd, size, chunks, sizeof chunks), done = 0;
    for (long c = first; c < first + count && c < n && done < budget; c++) {
        if (chunks[c]) {
            *cached += CHUNK;
            continue;
        }
        ssize_t r = pread(fd, buf, CHUNK, c * CHUNK);
        if (r <= 0)
            break;
        done += r;
    }
    return done;
}

struct ranked {
    char id[NAME_LEN];
    int uses;
};

static int by_uses(const void *x, const void *y)
{
    return ((const struct ranked *)y)->uses - ((const struct ranked *)x)->uses;
}

void preload_start(void)
{
    pid_t pid = fork();
    if (pid != 0)
        return;
    sigset_t all;
    sigfillset(&all);
    sigprocmask(SIG_UNBLOCK, &all, NULL);
    prctl(PR_SET_NAME, "perfd-preload");
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    idle_priority();

    // Wait out the start-up rush (the shell's first frames, apps the user
    // opens straight away), two minutes at most.
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    for (int i = 0; i < 24 && loadavg() > cores * 0.75; i++)
        sleep(5);
    long avail = meminfo("MemAvailable:") * 1024;
    if (avail < (long)cfg.preload_min_available_mb * 1024 * 1024) {
        log_info("not preloading: memory is short");
        _exit(0);
    }
    long budget = (long)cfg.preload_budget_mb * 1024 * 1024;
    if (budget > avail / 4)
        budget = avail / 4;
    long done = 0, cached = 0;

    for (int i = 0; i < cfg.n_preload_files && done < budget; i++) {
        glob_t g;
        if (glob(cfg.preload_files[i], 0, NULL, &g) != 0)
            continue;
        for (size_t j = 0; j < g.gl_pathc && done < budget; j++) {
            int fd = open(g.gl_pathv[j], O_RDONLY | O_CLOEXEC);
            struct stat st;
            if (fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode))
                done += read_range(fd, st.st_size, 0, (st.st_size + CHUNK - 1) / CHUNK, budget - done, &cached);
            if (fd >= 0)
                close(fd);
        }
        globfree(&g);
    }

    static struct ranked ranked[256];
    int n = 0;
    DIR *d = opendir(STORE);
    struct dirent *e;
    while (d && (e = readdir(d)) && n < 256) {
        if (!safe_id(e->d_name) || strstr(e->d_name, ".new"))
            continue;
        char file[512];
        snprintf(file, sizeof file, "%s/%s", STORE, e->d_name);
        snprintf(ranked[n].id, NAME_LEN, "%s", e->d_name);
        ranked[n++].uses = read_uses(file);
    }
    if (d)
        closedir(d);
    qsort(ranked, n, sizeof ranked[0], by_uses);

    int apps_done = 0;
    for (int i = 0; i < n && i < cfg.preload_apps && done < budget; i++) {
        char file[512], line[1024];
        snprintf(file, sizeof file, "%s/%s", STORE, ranked[i].id);
        FILE *f = fopen(file, "re");
        if (!f)
            continue;
        while (fgets(line, sizeof line, f) && done < budget) {
            long first, count;
            int off = 0;
            if (sscanf(line, "f %ld %ld %n", &first, &count, &off) != 2 || !off)
                continue;
            char *path = line + off;
            path[strcspn(path, "\n")] = 0;
            // Anything pushing memory out right now matters more.
            if (pressure_some10() > 5.0) {
                log_info("stopped preloading: memory is under pressure");
                fclose(f);
                _exit(0);
            }
            int fd = open(path, O_RDONLY | O_CLOEXEC);
            struct stat st;
            if (fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode))
                done += read_range(fd, st.st_size, first, count, budget - done, &cached);
            if (fd >= 0)
                close(fd);
        }
        fclose(f);
        apps_done++;
    }
    log_info("preloaded %ld MiB for %d apps (%ld MiB were already in memory)", done / (1024 * 1024), apps_done,
             cached / (1024 * 1024));
    _exit(0);
}
