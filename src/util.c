#include "minicr.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void vreport(const char *fmt, va_list ap, int with_errno) {
    int err = errno;
    fputs("minicr: ", stderr);
    vfprintf(stderr, fmt, ap);
    if (with_errno) fprintf(stderr, ": %s", strerror(err));
    fputc('\n', stderr);
}

void die(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vreport(fmt, ap, 0);
    va_end(ap);
    exit(1);
}

void die_errno(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vreport(fmt, ap, 1);
    va_end(ap);
    exit(1);
}

void log_warn(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vreport(fmt, ap, 0);
    va_end(ap);
}
