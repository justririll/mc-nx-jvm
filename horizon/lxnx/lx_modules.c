// OpenJDK modules image installer. The JDK's lib/modules image is packaged in the NRO's RomFS;
// a clean install gets it copied automatically before JVM startup, and corrupt/missing copies are
// repaired with streamed verification and atomic replacement. No empty placeholder is ever created.
#include "lx_modules.h"
#include "lx_sha256.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef LX_MODULES_HOST_TEST
static void modules_log(const char *fmt, ...) {
    (void)fmt;
}
#else
#include "lx.h"
#include "modules_meta.h"
#include <fcntl.h>
static void modules_log(const char *fmt, ...) {
    char line[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    lx_log_write(line, strlen(line));
}
#endif

#define MODULES_CHUNK (64 * 1024)
#define MODULES_DEFAULT_RESERVE (4LL * 1024 * 1024)

static int path_join(const char *a, const char *b, char *out, size_t cap) {
    int n = snprintf(out, cap, "%s%s%s", a, (a[0] && a[strlen(a) - 1] == '/') ? "" : "/", b);
    return n > 0 && (size_t)n < cap ? 0 : -1;
}

static int make_parent_dirs(const char *path) {
    char tmp[1024];
    if (snprintf(tmp, sizeof tmp, "%s", path) >= (int)sizeof tmp) return -1;
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        if (tmp[0] && mkdir(tmp, 0777) != 0 && errno != EEXIST) {
            struct stat st;
            if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
        }
        *p = '/';
    }
    return 0;
}

static int regular_size(const char *path, long long *size) {
    struct stat st;
    if (stat(path, &st) != 0) return errno == ENOENT ? 1 : -1;
    if (!S_ISREG(st.st_mode)) return -1;
    *size = (long long)st.st_size;
    return 0;
}

static int hash_file(const char *path, long long expected_size, char out_hex[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    unsigned char *buf = malloc(MODULES_CHUNK);
    if (!buf) { fclose(f); return -1; }
    LxSha256 sha;
    lx_sha256_init(&sha);
    long long total = 0;
    size_t n;
    while ((n = fread(buf, 1, MODULES_CHUNK, f)) > 0) {
        total += (long long)n;
        if (total > expected_size) { free(buf); fclose(f); return -1; }
        lx_sha256_update(&sha, buf, n);
    }
    int bad = ferror(f);
    free(buf);
    if (fclose(f) != 0) bad = 1;
    if (bad || total != expected_size) return -1;
    unsigned char digest[32];
    lx_sha256_final(&sha, digest);
    lx_sha256_hex(digest, out_hex);
    return 0;
}

static int file_valid(const char *path, long long expected_size, const char *expected_sha) {
    long long sz;
    if (regular_size(path, &sz) != 0 || sz != expected_size) return 0;
    char hex[65];
    if (hash_file(path, expected_size, hex) != 0) return 0;
    return strcmp(hex, expected_sha) == 0;
}

static void safe_unlink(const char *path) {
    if (path && path[0]) unlink(path);
}

static int promote(const char *from, const char *target, const char *bak, char *err, size_t errcap) {
    struct stat st;
    int had_target = stat(target, &st) == 0;
    if (had_target) {
        unlink(bak);
        if (rename(target, bak) != 0) {
            snprintf(err, errcap, "cannot move existing modules aside: %s", strerror(errno));
            return -1;
        }
    }
    if (rename(from, target) != 0) {
        int e = errno;
        if (had_target) rename(bak, target);
        snprintf(err, errcap, "cannot replace modules file: %s", strerror(e));
        return -1;
    }
    if (had_target) unlink(bak);
    return 0;
}

int lx_modules_install(const LxModulesRequest *req, char *err, size_t errcap) {
    if (err && errcap) err[0] = 0;
    if (!req || !req->root || !req->source || req->expected_size <= 0 ||
        !req->expected_sha256 || strlen(req->expected_sha256) != 64) {
        snprintf(err, errcap, "invalid modules installation request");
        return LX_MODULES_ERR_IO;
    }
    char target[1024], part[1040], bak[1040];
    if (path_join(req->root, "jre/lib/modules", target, sizeof target) ||
        snprintf(part, sizeof part, "%s.part", target) >= (int)sizeof part ||
        snprintf(bak, sizeof bak, "%s.bak", target) >= (int)sizeof bak) {
        snprintf(err, errcap, "path too long");
        return LX_MODULES_ERR_IO;
    }
    long long expected_size = req->expected_size;
    long long reserve = req->reserve_bytes > 0 ? req->reserve_bytes : MODULES_DEFAULT_RESERVE;

    // Recover a valid previous copy before doing any I/O on the payload.
    if (file_valid(target, expected_size, req->expected_sha256)) {
        modules_log("jre modules: reusing valid %s (%lld bytes)\n", target, expected_size);
        if (req->progress) req->progress(req->progress_user, expected_size, expected_size);
        return LX_MODULES_OK;
    }
    if (file_valid(bak, expected_size, req->expected_sha256)) {
        if (unlink(target) != 0 && errno != ENOENT) {
            snprintf(err, errcap, "cannot remove corrupt modules file before recovery: %s", strerror(errno));
            return LX_MODULES_ERR_IO;
        }
        if (rename(bak, target) == 0) {
            modules_log("jre modules: recovered interrupted replacement from backup\n");
            if (req->progress) req->progress(req->progress_user, expected_size, expected_size);
            return LX_MODULES_OK;
        }
    }
    if (file_valid(part, expected_size, req->expected_sha256)) {
        if (promote(part, target, bak, err, errcap) == 0) {
            modules_log("jre modules: recovered verified partial copy\n");
            if (req->progress) req->progress(req->progress_user, expected_size, expected_size);
            return LX_MODULES_OK;
        }
    }
    safe_unlink(part);
    {
        struct stat st;
        if (stat(target, &st) == 0 && S_ISDIR(st.st_mode)) {
            snprintf(err, errcap, "%s is a directory, expected the JDK modules image file", target);
            return LX_MODULES_ERR_IO;
        }
    }

    long long src_size;
    int src_rc = regular_size(req->source, &src_size);
    if (src_rc == 1) {
        snprintf(err, errcap, "embedded JDK modules payload missing at %s", req->source);
        return LX_MODULES_ERR_NOT_FOUND;
    }
    if (src_rc != 0) {
        snprintf(err, errcap, "cannot read embedded JDK modules payload at %s", req->source);
        return LX_MODULES_ERR_IO;
    }
    if (src_size != expected_size) {
        snprintf(err, errcap, "embedded JDK modules payload size mismatch: got %lld, expected %lld",
                 src_size, expected_size);
        return LX_MODULES_ERR_SIZE;
    }
    if (req->free_space) {
        long long free_bytes = req->free_space(req->free_user);
        if (free_bytes >= 0 && free_bytes < expected_size + reserve) {
            snprintf(err, errcap, "not enough free space for JDK modules: need %lld MiB, have %lld MiB",
                     (expected_size + reserve) >> 20, free_bytes >> 20);
            return LX_MODULES_ERR_SPACE;
        }
    }
    if (make_parent_dirs(target) != 0) {
        snprintf(err, errcap, "cannot create directory for %s: %s", target, strerror(errno));
        return LX_MODULES_ERR_IO;
    }

    FILE *in = fopen(req->source, "rb");
    if (!in) {
        snprintf(err, errcap, "cannot open embedded JDK modules payload: %s", strerror(errno));
        return LX_MODULES_ERR_NOT_FOUND;
    }
    FILE *out = fopen(part, "wb");
    if (!out) {
        int e = errno;
        fclose(in);
        snprintf(err, errcap, "cannot create temporary modules file: %s", strerror(e));
        return LX_MODULES_ERR_IO;
    }
    setvbuf(in, NULL, _IOFBF, MODULES_CHUNK);
    setvbuf(out, NULL, _IOFBF, MODULES_CHUNK);
    unsigned char *buf = malloc(MODULES_CHUNK);
    if (!buf) {
        fclose(in);
        fclose(out);
        safe_unlink(part);
        snprintf(err, errcap, "out of memory for modules copy buffer");
        return LX_MODULES_ERR_IO;
    }
    LxSha256 sha;
    lx_sha256_init(&sha);
    long long done = 0, next_report = 0;
    int failure = 0, cancelled = 0;
    if (req->progress) req->progress(req->progress_user, 0, expected_size);
    while (done < expected_size) {
        if (req->cancel && req->cancel(req->cancel_user)) { cancelled = 1; break; }
        size_t want = (size_t)((expected_size - done) < MODULES_CHUNK ? (expected_size - done) : MODULES_CHUNK);
        size_t got = fread(buf, 1, want, in);
        if (got == 0) { failure = 1; break; }
        if (fwrite(buf, 1, got, out) != got) { failure = 1; break; }
        lx_sha256_update(&sha, buf, got);
        done += (long long)got;
        if (done >= next_report || done == expected_size) {
            next_report = done + (1024 * 1024);
            if (req->progress) req->progress(req->progress_user, done, expected_size);
        }
        if (got < want && done < expected_size && feof(in)) { failure = 1; break; }
    }
    free(buf);
    int close_in = fclose(in) != 0;
    int flush_bad = fflush(out) != 0;
#ifndef LX_MODULES_HOST_TEST
    if (!failure && !cancelled && !flush_bad) {
        if (fsync(fileno(out)) != 0 && errno != EINVAL && errno != ENOSYS) flush_bad = 1;
    }
#endif
    int close_out = fclose(out) != 0;
    if (cancelled) {
        safe_unlink(part);
        snprintf(err, errcap, "JDK modules installation cancelled");
        return LX_MODULES_ERR_CANCEL;
    }
    if (failure || close_in || flush_bad || close_out || done != expected_size) {
        safe_unlink(part);
        snprintf(err, errcap, "I/O failure while copying JDK modules (%lld of %lld bytes)", done, expected_size);
        return LX_MODULES_ERR_IO;
    }
    unsigned char digest[32];
    char hex[65];
    lx_sha256_final(&sha, digest);
    lx_sha256_hex(digest, hex);
    if (strcmp(hex, req->expected_sha256) != 0) {
        safe_unlink(part);
        snprintf(err, errcap, "embedded JDK modules payload failed SHA-256 verification");
        return LX_MODULES_ERR_DIGEST;
    }
    if (file_valid(part, expected_size, req->expected_sha256) != 1) {
        safe_unlink(part);
        snprintf(err, errcap, "temporary JDK modules file failed verification");
        return LX_MODULES_ERR_DIGEST;
    }
    if (promote(part, target, bak, err, errcap) != 0) {
        safe_unlink(part);
        return LX_MODULES_ERR_IO;
    }
    modules_log("jre modules: installed %s (%lld bytes, sha256 %s)\n", target, expected_size, hex);
    if (req->progress) req->progress(req->progress_user, expected_size, expected_size);
    return LX_MODULES_OK;
}

#ifndef LX_MODULES_HOST_TEST
static long long switch_free_space(void *user) {
    (void)user;
    FsFileSystem *sd = fsdevGetDeviceFileSystem("sdmc");
    s64 free_bytes = 0;
    if (!sd || R_FAILED(fsFsGetFreeSpace(sd, "/", &free_bytes))) return -1;
    return (long long)free_bytes;
}

static int modules_romfs_mounted;
static void modules_romfs_unmount(void) {
    if (modules_romfs_mounted) {
        romfsExit();
        modules_romfs_mounted = 0;
    }
}
static LxModulesRequest production_request(const char *source) {
    if (!modules_romfs_mounted) {
        Result rc = romfsInit();
        if (R_FAILED(rc)) lx_logf("jre modules: romfsInit failed (%#x)\n", rc);
        else modules_romfs_mounted = 1;
    }
    LxModulesRequest req;
    memset(&req, 0, sizeof req);
    req.root = LX_ROOT;
    req.source = source;
    req.expected_size = LX_BUILTIN_MODULES_SIZE;
    req.expected_sha256 = LX_BUILTIN_MODULES_SHA256;
    req.free_space = switch_free_space;
    req.reserve_bytes = 4LL * 1024 * 1024;
    return req;
}

typedef struct {
    const char *rel;
    int required;
} JreSupportFile;
static const JreSupportFile jre_support_files[] = {
    { "conf/security/java.security", 1 },
    { "conf/logging.properties", 0 },
    { "conf/net.properties", 0 },
    { "conf/sound.properties", 0 },
    { "conf/jaxp.properties", 0 },
    { "conf/jaxp-strict.properties.template", 0 },
    { "conf/management/management.properties", 0 },
    { "conf/management/jmxremote.access", 0 },
    { "conf/management/jmxremote.password.template", 0 },
    { "conf/sdp/sdp.conf.template", 0 },
    { "conf/security/policy/README.txt", 0 },
    { "conf/security/policy/unlimited/default_local.policy", 1 },
    { "conf/security/policy/unlimited/default_US_export.policy", 1 },
    { "conf/security/policy/limited/default_local.policy", 0 },
    { "conf/security/policy/limited/default_US_export.policy", 0 },
    { "conf/security/policy/limited/exempt_local.policy", 0 },
    { "lib/tzdb.dat", 1 },
    { "lib/jvm.cfg", 1 },
    { "lib/fontconfig.properties", 1 },
    { "lib/fonts/fallback.ttf", 1 },
    { "lib/security/cacerts", 0 },
};

static int install_jre_support_files(const char *root, const char *romfs_prefix, char *err, size_t errcap) {
    if (err && errcap) err[0] = 0;
    int installed = 0, verified = 0;
    char jre_root[1024];
    if (path_join(root, "jre", jre_root, sizeof jre_root) != 0) {
        snprintf(err, errcap, "JRE support destination path too long");
        return LX_MODULES_ERR_IO;
    }
    for (size_t i = 0; i < sizeof jre_support_files / sizeof jre_support_files[0]; i++) {
        const char *rel = jre_support_files[i].rel;
        char src[1024], dst[1024], part[1040], bak[1040];
        if (path_join(romfs_prefix, rel, src, sizeof src) != 0 ||
            path_join(jre_root, rel, dst, sizeof dst) != 0 ||
            snprintf(part, sizeof part, "%s.part", dst) >= (int)sizeof part ||
            snprintf(bak, sizeof bak, "%s.bak", dst) >= (int)sizeof bak) {
            snprintf(err, errcap, "JRE support path too long: %s", rel);
            return LX_MODULES_ERR_IO;
        }
        struct stat sst;
        if (stat(src, &sst) != 0 || !S_ISREG(sst.st_mode) || sst.st_size <= 0) {
            if (jre_support_files[i].required) {
                snprintf(err, errcap, "required JRE support file missing from RomFS: %s", rel);
                return LX_MODULES_ERR_NOT_FOUND;
            }
            continue;
        }
        struct stat dstst;
        if (stat(dst, &dstst) == 0 && S_ISREG(dstst.st_mode) &&
            dstst.st_size > 0 && dstst.st_size == sst.st_size) {
            verified++;
            continue;
        }
        if (make_parent_dirs(dst) != 0) {
            snprintf(err, errcap, "cannot create directory for %.128s: %.64s", dst, strerror(errno));
            return LX_MODULES_ERR_IO;
        }
        FILE *in = fopen(src, "rb");
        if (!in) {
            snprintf(err, errcap, "cannot open JRE support file %.128s: %.64s", src, strerror(errno));
            return LX_MODULES_ERR_NOT_FOUND;
        }
        FILE *out = fopen(part, "wb");
        if (!out) {
            int e = errno;
            fclose(in);
            snprintf(err, errcap, "cannot create temporary JRE support file %.128s: %.64s", part, strerror(e));
            return LX_MODULES_ERR_IO;
        }
        unsigned char buf[16384];
        int failure = 0;
        for (;;) {
            size_t got = fread(buf, 1, sizeof buf, in);
            if (got > 0 && fwrite(buf, 1, got, out) != got) { failure = 1; break; }
            if (got < sizeof buf) {
                if (ferror(in)) failure = 1;
                break;
            }
        }
        int close_in = fclose(in) != 0;
        int flush_bad = fflush(out) != 0;
        int close_out = fclose(out) != 0;
        if (failure || close_in || flush_bad || close_out) {
            safe_unlink(part);
            snprintf(err, errcap, "I/O failure while copying JRE support file %s", rel);
            return LX_MODULES_ERR_IO;
        }
        if (promote(part, dst, bak, err, errcap) != 0) {
            safe_unlink(part);
            return LX_MODULES_ERR_IO;
        }
        installed++;
    }
    modules_log("jre support: %d installed, %d verified\n", installed, verified);
    return LX_MODULES_OK;
}

static void auto_progress(void *user, long long done, long long total) {
    int *last_pct = (int *)user;
    if (total <= 0) return;
    int pct = (int)((done * 100) / total);
    if (pct / 10 != *last_pct) {
        *last_pct = pct / 10;
        char line[96];
        snprintf(line, sizeof line, "jre modules: progress %d%% (%lld/%lld bytes)\n", pct, done, total);
        modules_log("%s", line);
        lx_log_flush();
    }
}

int lx_jre_modules_ensure_auto(void) {
    char err[256] = "";
    LxModulesRequest req = production_request("romfs:/modules");
    int last_pct = -1;
    req.progress = auto_progress;
    req.progress_user = &last_pct;
    modules_log("jre modules: checking installation before JVM startup\n");
    lx_log_flush();
    int rc = lx_modules_install(&req, err, sizeof err);
    if (rc == LX_MODULES_OK)
        rc = install_jre_support_files(LX_ROOT, "romfs:/jre", err, sizeof err);
    if (rc != LX_MODULES_OK) {
        lx_logf("jre modules: installation failed: %s\n", err);
        lx_log_flush();
    } else {
        modules_log("jre modules: installation complete; continuing to JVM initialization\n");
        lx_log_flush();
    }
    modules_romfs_unmount();
    return rc;
}

int lx_jre_modules_ensure_interactive(lx_modules_progress_fn progress, void *progress_user,
                                      lx_modules_cancel_fn cancel, void *cancel_user,
                                      char *err, size_t errcap) {
    char local_err[256] = "";
    LxModulesRequest req = production_request("romfs:/modules");
    req.progress = progress;
    req.progress_user = progress_user;
    req.cancel = cancel;
    req.cancel_user = cancel_user;
    modules_log("jre modules: checking installation from launcher\n");
    lx_log_flush();
    int rc = lx_modules_install(&req, local_err, sizeof local_err);
    if (rc == LX_MODULES_OK)
        rc = install_jre_support_files(LX_ROOT, "romfs:/jre", local_err, sizeof local_err);
    if (err && errcap) snprintf(err, errcap, "%s", local_err);
    if (rc != LX_MODULES_OK) {
        modules_log("jre modules: installation failed: %s\n", local_err);
        lx_log_flush();
    } else {
        modules_log("jre modules: installation complete before game downloads\n");
        lx_log_flush();
    }
    modules_romfs_unmount();
    return rc;
}
#endif
