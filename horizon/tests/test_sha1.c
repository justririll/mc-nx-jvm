#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../lxnx/lx_sha1.h"
int main(int argc, char **argv) {
    int failures = 0;
    LxSha1 c; unsigned char d[20]; char hex[41];
    lx_sha1_init(&c); lx_sha1_update(&c, "abc", 3); lx_sha1_final(&c, d); lx_sha1_hex(d, hex);
    if (strcmp(hex, "a9993e364706816aba3e25717850c26c9cd0d89d")) { printf("FAIL abc %s\n", hex); failures++; }
    if (argc > 1) {
        char fh[41];
        if (lx_sha1_file(argv[1], -1, fh) != 0) { printf("FAIL file read\n"); failures++; }
        printf("sha1_file=%s\n", fh);
    }
    printf(failures ? "sha1_test: FAILED (%d)\n" : "sha1_test: PASS\n", failures);
    return failures ? 1 : 0;
}
