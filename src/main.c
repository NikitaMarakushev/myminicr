#define _GNU_SOURCE
#include "minicr.h"
#include <limits.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define STACK_SIZE (1024 * 1024)

static void usage(const char *prog) {
    fprintf(stderr,
        "usage: %s run [options] -- command [args...]\n"
        "  --rootfs PATH    root filesystem directory (required)\n"
        "  --hostname NAME  hostname inside container (default: minicr)\n"
        "  --share-net      keep host network namespace\n", prog);
    exit(2);
}

int main(int argc, char **argv) {
    if (argc < 3 || strcmp(argv[1], "run") != 0)
        usage(argv[0]);

    config cfg = { .rootfs = NULL, .hostname = "minicr", .argv = NULL, .share_net = 0 };

    int i = 2;
    for (; i < argc; i++) {
        if (strcmp(argv[i], "--rootfs") == 0 && i + 1 < argc) cfg.rootfs = argv[++i];
        else if (strcmp(argv[i], "--hostname") == 0 && i + 1 < argc) cfg.hostname = argv[++i];
        else if (strcmp(argv[i], "--share-net") == 0) cfg.share_net = 1;
        else if (strcmp(argv[i], "--") == 0) { i++; break; }
        else usage(argv[0]);
    }

    if (cfg.rootfs == NULL || i >= argc)
        usage(argv[0]);
    cfg.argv = &argv[i];

    char resolved[PATH_MAX];
    if (realpath(cfg.rootfs, resolved) == NULL)
        die_errno("realpath %s", cfg.rootfs);
    cfg.rootfs = resolved;

    if (geteuid() != 0)
        die("must run as root, try sudo");

    int flags = CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWIPC | SIGCHLD;
    if (!cfg.share_net) flags |= CLONE_NEWNET;

    void *stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (stack == MAP_FAILED)
        die_errno("mmap stack");

    pid_t pid = clone(child_main, (char *)stack + STACK_SIZE, flags, &cfg);
    if (pid == -1)
        die_errno("clone");

    int status = 0;
    if (waitpid(pid, &status, 0) == -1)
        die_errno("waitpid");

    munmap(stack, STACK_SIZE);

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}
