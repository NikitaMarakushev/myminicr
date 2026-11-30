#include "minicr.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CG_ROOT "/sys/fs/cgroup"
#define CG_SUBTREE CG_ROOT "/minicr"

static int join_path(char *dst, size_t cap, const char *dir, const char *leaf) {
    int n = snprintf(dst, cap, "%s/%s", dir, leaf);
    if (n < 0 || (size_t)n >= cap) return -1;
    return 0;
}

static int read_file(const char *path, char *buf, size_t len) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t n = fread(buf, 1, len - 1, f);
    buf[n] = '\0';
    fclose(f);
    return 0;
}

static int write_file(const char *path, const char *value) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) return -1;
    size_t len = strlen(value);
    ssize_t n = write(fd, value, len);
    int saved = errno;
    close(fd);
    errno = saved;
    return n == (ssize_t)len ? 0 : -1;
}

static int listed(const char *dir, const char *file, const char *name) {
    char path[4096];
    char buf[4096];
    if (join_path(path, sizeof(path), dir, file) != 0) return 0;
    if (read_file(path, buf, sizeof(buf)) != 0) return 0;
    char *save = NULL;
    for (char *t = strtok_r(buf, " \n\t", &save); t; t = strtok_r(NULL, " \n\t", &save))
        if (strcmp(t, name) == 0) return 1;
    return 0;
}

int cgroup_available(void) {
    struct stat st;
    return stat(CG_ROOT "/cgroup.controllers", &st) == 0;
}

int cgroup_has_controller(const char *name) {
    return listed(CG_ROOT, "cgroup.controllers", name);
}

static int enable_controller(const char *dir, const char *name) {
    if (!listed(dir, "cgroup.controllers", name)) {
        log_warn("controller %s not available in %s", name, dir);
        return -1;
    }
    if (listed(dir, "cgroup.subtree_control", name)) return 0;

    char path[4096];
    char value[64];
    if (join_path(path, sizeof(path), dir, "cgroup.subtree_control") != 0) return -1;
    int n = snprintf(value, sizeof(value), "+%s", name);
    if (n < 0 || (size_t)n >= sizeof(value)) return -1;

    if (write_file(path, value) != 0) {
        log_warn("enable %s in %s: %s", name, dir, strerror(errno));
        return -1;
    }
    return 0;
}

int cgroup_setup(cgroup *cg, pid_t pid, long memory_max, long pids_max) {
    cg->active = 0;
    cg->path[0] = '\0';

    if (!cgroup_available()) {
        log_warn("cgroup v2 not mounted at %s", CG_ROOT);
        return -1;
    }

    if (memory_max > 0 && enable_controller(CG_ROOT, "memory") != 0) return -1;
    if (pids_max > 0 && enable_controller(CG_ROOT, "pids") != 0) return -1;

    if (mkdir(CG_SUBTREE, 0755) != 0 && errno != EEXIST) {
        log_warn("mkdir %s: %s", CG_SUBTREE, strerror(errno));
        return -1;
    }

    if (memory_max > 0 && enable_controller(CG_SUBTREE, "memory") != 0) return -1;
    if (pids_max > 0 && enable_controller(CG_SUBTREE, "pids") != 0) return -1;

    int n = snprintf(cg->path, sizeof(cg->path), "%s/%ld", CG_SUBTREE, (long)pid);
    if (n < 0 || (size_t)n >= sizeof(cg->path)) return -1;

    if (mkdir(cg->path, 0755) != 0) {
        log_warn("mkdir %s: %s", cg->path, strerror(errno));
        cg->path[0] = '\0';
        return -1;
    }
    cg->active = 1;

    char path[4096];
    char value[64];

    if (memory_max > 0) {
        if (join_path(path, sizeof(path), cg->path, "memory.swap.max") == 0)
            write_file(path, "0");

        if (join_path(path, sizeof(path), cg->path, "memory.max") != 0) return -1;
        snprintf(value, sizeof(value), "%ld", memory_max);
        if (write_file(path, value) != 0) {
            log_warn("set memory.max: %s", strerror(errno));
            return -1;
        }
    }

    if (pids_max > 0) {
        if (join_path(path, sizeof(path), cg->path, "pids.max") != 0) return -1;
        snprintf(value, sizeof(value), "%ld", pids_max);
        if (write_file(path, value) != 0) {
            log_warn("set pids.max: %s", strerror(errno));
            return -1;
        }
    }

    if (join_path(path, sizeof(path), cg->path, "cgroup.procs") != 0) return -1;
    snprintf(value, sizeof(value), "%ld", (long)pid);
    if (write_file(path, value) != 0) {
        log_warn("attach pid %ld: %s", (long)pid, strerror(errno));
        return -1;
    }

    return 0;
}

void cgroup_cleanup(cgroup *cg) {
    if (!cg->active) return;
    for (int i = 0; i < 50; i++) {
        if (rmdir(cg->path) == 0) {
            cg->active = 0;
            return;
        }
        if (errno != EBUSY) break;
        usleep(20000);
    }
    log_warn("cannot remove %s: %s", cg->path, strerror(errno));
}

int cgroup_doctor(void) {
    printf("euid: %d\n", (int)geteuid());

    if (!cgroup_available()) {
        printf("cgroup v2: NOT available at %s\n", CG_ROOT);
        return 1;
    }

    char buf[4096];
    printf("cgroup v2: mounted at %s\n", CG_ROOT);

    if (read_file(CG_ROOT "/cgroup.controllers", buf, sizeof(buf)) == 0)
        printf("root controllers: %s", buf);
    if (read_file(CG_ROOT "/cgroup.subtree_control", buf, sizeof(buf)) == 0)
        printf("root subtree_control: %s", buf);

    printf("memory: %s\n", cgroup_has_controller("memory") ? "available" : "MISSING");
    printf("pids:   %s\n", cgroup_has_controller("pids") ? "available" : "MISSING");
    return 0;
}

long parse_size(const char *s) {
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || v < 0) return -1;
    if (*end == '\0') return v;

    long mult;
    switch (*end) {
        case 'k': case 'K': mult = 1024L; break;
        case 'm': case 'M': mult = 1024L * 1024L; break;
        case 'g': case 'G': mult = 1024L * 1024L * 1024L; break;
        default: return -1;
    }
    if (end[1] != '\0') return -1;
    if (v > LONG_MAX / mult) return -1;
    return v * mult;
}
