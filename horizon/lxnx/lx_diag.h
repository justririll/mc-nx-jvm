// Portable startup diagnostic helpers (host-testable, no libnx dependency).
#pragma once
#include <stddef.h>

// Formats an actionable failure message when the 8 MiB Java main stack allocation fails.
int lx_format_stack_failure(char *out, size_t cap, unsigned stack_mib, const char *heap_hint,
                            int applet_type, unsigned long long used_mib,
                            unsigned long long total_mib);
