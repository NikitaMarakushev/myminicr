#include "minicr.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

int isolate_fs(const char *rootfs) {
    char put_old[PATH_MAX];

    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) != 0)
        die_errno("make mounts private");

    if (mount(rootfs, rootfs, NULL, MS_BIND | MS_REC, NULL) != 0)
        die_errno("bind mount rootfs");

    if (snprintf(put_old, sizeof(put_old), "%s/.minicr_old", rootfs) >= (int)sizeof(put_old))
        die("rootfs path too long");

    if (mkdir(put_old, 0700) != 0 && errno != EEXIST)
        die_errno("mkdir put_old");

    if (syscall(SYS_pivot_root, rootfs, put_old) != 0)
        die_errno("pivot_root");

    if (chdir("/") != 0)
        die_errno("chdir /");

    if (umount2("/.minicr_old", MNT_DETACH) != 0)
        die_errno("umount old root");

    if (rmdir("/.minicr_old") != 0)
        log_warn("rmdir old root");

    if (mkdir("/proc", 0555) != 0 && errno != EEXIST)
        die_errno("mkdir /proc");

    if (mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0)
        die_errno("mount proc");

    return 0;
}

int child_main(void *arg) {
    config *cfg = arg;

    if (cfg->sync_fd >= 0) {
        char byte;
        ssize_t n = read(cfg->sync_fd, &byte, 1);
        close(cfg->sync_fd);
        if (n != 1) die("parent did not confirm cgroup setup");
    }

    if (sethostname(cfg->hostname, strlen(cfg->hostname)) != 0)
        die_errno("sethostname");

    isolate_fs(cfg->rootfs);

    execvp(cfg->argv[0], cfg->argv);
    die_errno("exec %s", cfg->argv[0]);
    return 1;
}
