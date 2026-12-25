#include "lx_diag.h"
#include <stdio.h>

int lx_format_stack_failure(char *out, size_t cap, unsigned stack_mib, const char *heap_hint,
                            int applet_type, unsigned long long used_mib,
                            unsigned long long total_mib) {
    if (!out || !cap) return -1;
    int n = snprintf(out, cap,
        "FATAL: main stack allocation failed (requested %u MiB, align 4096); applet_type=%d; "
        "memory=%llu/%llu MiB; selected heap %s; use Title Override, close background apps, "
        "or lower JVM RAM/resolution; logs: sdmc:/mc/lx.log and lx.prev.log",
        stack_mib, applet_type, used_mib, total_mib, heap_hint ? heap_hint : "unknown");
    return n >= 0 && (size_t)n < cap ? 0 : -1;
}
