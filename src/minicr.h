#ifndef MINICR_H
#define MINICR_H

#include <sys/types.h>

typedef struct {
    char *rootfs;
    const char *hostname;
    char **argv;
    int share_net;
    long memory_max;
    long pids_max;
    int sync_fd;
} config;

typedef struct {
    char path[4096];
    int active;
} cgroup;

void die(const char *fmt, ...);
void die_errno(const char *fmt, ...);
void log_warn(const char *fmt, ...);

int isolate_fs(const char *rootfs);
int child_main(void *arg);

int cgroup_available(void);
int cgroup_has_controller(const char *name);
int cgroup_setup(cgroup *cg, pid_t pid, long memory_max, long pids_max);
void cgroup_cleanup(cgroup *cg);
int cgroup_doctor(void);

long parse_size(const char *s);

#endif
