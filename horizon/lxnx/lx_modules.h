// OpenJDK modules image installation (NRO RomFS payload -> sdmc:/mc/jre/lib/modules).
#pragma once
#include <stddef.h>

typedef void (*lx_modules_progress_fn)(void *user, long long done, long long total);
typedef int (*lx_modules_cancel_fn)(void *user);
typedef long long (*lx_modules_free_space_fn)(void *user);

typedef struct {
    const char *root;               // e.g. LX_ROOT ("sdmc:/mc") or host test dir
    const char *source;             // e.g. "romfs:/modules" or host test file
    long long expected_size;
    const char *expected_sha256;    // lowercase 64 hex chars
    lx_modules_progress_fn progress;
    void *progress_user;
    lx_modules_cancel_fn cancel;
    void *cancel_user;
    lx_modules_free_space_fn free_space;
    void *free_user;
    long long reserve_bytes;        // safety margin in addition to expected_size
} LxModulesRequest;

enum {
    LX_MODULES_OK = 0,
    LX_MODULES_ERR_NOT_FOUND = 1,
    LX_MODULES_ERR_IO = 2,
    LX_MODULES_ERR_SIZE = 3,
    LX_MODULES_ERR_DIGEST = 4,
    LX_MODULES_ERR_SPACE = 5,
    LX_MODULES_ERR_CANCEL = 6,
};

// Portable installer core shared by production and host tests.
int lx_modules_install(const LxModulesRequest *req, char *err, size_t errcap);

#ifndef LX_MODULES_HOST_TEST
// Production wrappers in lx_modules.c (call from lx_main.c / lx_launcher.c).
int lx_jre_modules_ensure_auto(void);
int lx_jre_modules_ensure_interactive(lx_modules_progress_fn progress, void *progress_user,
                                      lx_modules_cancel_fn cancel, void *cancel_user,
                                      char *err, size_t errcap);
#endif
