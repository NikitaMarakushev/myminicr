#ifndef MINICR_H
#define MINICR_H

typedef struct {
    char *rootfs;
    const char *hostname;
    char **argv;
    int share_net;
} config;

void die(const char *fmt, ...);
void die_errno(const char *fmt, ...);
void log_warn(const char *fmt, ...);

int isolate_fs(const char *rootfs);
int child_main(void *arg);

#endif
