// Controlled fault-injection test for the main-stack allocation failure diagnostics.
#include <stdio.h>
#include <string.h>
#include "../lxnx/lx_diag.h"

static void *mock_alloc_stack(int inject_fault, size_t alignment, size_t size) {
    (void)alignment; (void)size;
    return inject_fault ? NULL : (void *)0x1000;
}

int main(void) {
    int failures = 0;
    void *ok = mock_alloc_stack(0, 4096, 8u << 20);
    if (!ok) failures++;
    void *fault = mock_alloc_stack(1, 4096, 8u << 20);
    if (fault) failures++;
    char msg[512] = "";
    if (lx_format_stack_failure(msg, sizeof msg, 8, "-Xmx896m", 0, 3300, 3312) != 0) failures++;
    const char *must[] = {
        "FATAL: main stack allocation failed", "requested 8 MiB", "applet_type=0",
        "memory=3300/3312 MiB", "-Xmx896m", "Title Override", "lower JVM RAM/resolution",
        "lx.log", "lx.prev.log"
    };
    for (size_t i = 0; i < sizeof must / sizeof must[0]; i++) {
        if (!strstr(msg, must[i])) {
            printf("FAIL: diagnostic missing '%s': %s\n", must[i], msg);
            failures++;
        }
    }
    if (lx_format_stack_failure(msg, 16, 8, "x", 0, 0, 0) != -1) {
        printf("FAIL: truncated buffer not rejected\n");
        failures++;
    }
    printf(failures ? "diag_test: FAILED (%d)\n" : "diag_test: PASS (mocked NULL fault injection)\n", failures);
    return failures ? 1 : 0;
}
