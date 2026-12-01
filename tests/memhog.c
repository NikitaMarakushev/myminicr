#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    size_t mb = argc > 1 ? (size_t)strtoul(argv[1], NULL, 10) : 256;
    size_t chunk = 1024 * 1024;

    for (size_t i = 0; i < mb; i++) {
        char *p = malloc(chunk);
        if (!p) {
            printf("malloc failed at %zu MiB\n", i);
            return 1;
        }
        memset(p, 1, chunk);
        printf("touched %zu MiB\n", i + 1);
        fflush(stdout);
    }
    printf("done\n");
    return 0;
}
