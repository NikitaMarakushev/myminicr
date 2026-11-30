#include "minicr.h"
#include <limits.h>
#include <sched.h>
#include <signal.h>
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
        "  --memory SIZE    memory limit, e.g. 64M, 1G, 1048576\n"
        "  --pids N         maximum number of processes\n"
        "  --share-net      keep host network namespace\n"
        "       %s doctor   show cgroup v2 availability\n", prog, prog);
    exit(2);
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "doctor") == 0)
        return cgroup_doctor();

    if (argc < 3 || strcmp(argv[1], "run") != 0)
        usage(argv[0]);

    config cfg = { .rootfs = NULL, .hostname = "minicr", .argv = NULL,
                   .share_net = 0, .memory_max = 0, .pids_max = 0, .sync_fd = -1 };

    int i = 2;
    for (; i < argc; i++) {
        if (strcmp(argv[i], "--rootfs") == 0 && i + 1 < argc) cfg.rootfs = argv[++i];
        else if (strcmp(argv[i], "--hostname") == 0 && i + 1 < argc) cfg.hostname = argv[++i];
        else if (strcmp(argv[i], "--share-net") == 0) cfg.share_net = 1;
        else if (strcmp(argv[i], "--memory") == 0 && i + 1 < argc) {
            cfg.memory_max = parse_size(argv[++i]);
            if (cfg.memory_max <= 0) die("invalid --memory value");
        }
        else if (strcmp(argv[i], "--pids") == 0 && i + 1 < argc) {
            cfg.pids_max = strtol(argv[++i], NULL, 10);
            if (cfg.pids_max <= 0) die("invalid --pids value");
        }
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

    int sync_pipe[2];
    if (pipe(sync_pipe) != 0)
        die_errno("pipe");
    cfg.sync_fd = sync_pipe[0];

    int flags = CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWIPC | SIGCHLD;
    if (!cfg.share_net) flags |= CLONE_NEWNET;

    void *stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (stack == MAP_FAILED)
        die_errno("mmap stack");

    pid_t pid = clone(child_main, (char *)stack + STACK_SIZE, flags, &cfg);
    if (pid == -1)
        die_errno("clone");

    close(sync_pipe[0]);

    cgroup cg = { .path = "", .active = 0 };
    if (cfg.memory_max > 0 || cfg.pids_max > 0) {
        if (cgroup_setup(&cg, pid, cfg.memory_max, cfg.pids_max) != 0) {
            kill(pid, SIGKILL);
            waitpid(pid, NULL, 0);
            close(sync_pipe[1]);
            cgroup_cleanup(&cg);
            munmap(stack, STACK_SIZE);
            die("cgroup setup failed, run 'minicr doctor'");
        }
    }

    if (write(sync_pipe[1], "1", 1) != 1) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        close(sync_pipe[1]);
        cgroup_cleanup(&cg);
        munmap(stack, STACK_SIZE);
        die_errno("sync write");
    }
    close(sync_pipe[1]);

    int status = 0;
    if (waitpid(pid, &status, 0) == -1)
        die_errno("waitpid");

    cgroup_cleanup(&cg);
    munmap(stack, STACK_SIZE);

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}
