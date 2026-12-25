// Host tests for the actual production modules installer core (lx_modules.c compiled with LX_MODULES_HOST_TEST).
// Covers fresh install, reuse, truncated/same-size corruption, interrupted copy/backup recovery, low space,
// corrupt payload, and cancellation. Run with a temp root on the HDD.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../lxnx/lx_modules.h"
#include "../lxnx/lx_sha256.h"

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } } while (0)

static int failures;
static long long simulated_free = 4LL * 1024 * 1024 * 1024;
static long long cancel_after = -1;
static long long progress_max, progress_calls;
static int progress_monotonic = 1, last_done;

static long long test_free(void *u) { (void)u; return simulated_free; }
static int test_cancel(void *u) { (void)u; return cancel_after >= 0 && progress_max >= cancel_after; }
static void test_progress(void *u, long long done, long long total) {
    (void)u;
    if (done < last_done) progress_monotonic = 0;
    last_done = (int)done;
    if (done > progress_max) progress_max = done;
    if (done > total) progress_monotonic = 0;
    progress_calls++;
}

static void mkdirs(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
    }
    mkdir(tmp, 0777);
}

static void mkdir_parents(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
    }
}

static void write_bytes(const char *path, const unsigned char *buf, size_t n) {
    mkdir_parents(path);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    if (n && fwrite(buf, 1, n, f) != n) { perror("fwrite"); exit(2); }
    fclose(f);
}

static unsigned char *read_file(const char *path, size_t *out_n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    unsigned char *b = malloc((size_t)n + 1);
    if (!b) exit(2);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *out_n = (size_t)n;
    return b;
}

static void sha_hex(const unsigned char *buf, size_t n, char out[65]) {
    LxSha256 ctx; lx_sha256_init(&ctx); lx_sha256_update(&ctx, buf, n);
    unsigned char d[32]; lx_sha256_final(&ctx, d); lx_sha256_hex(d, out);
}

static int exists(const char *path) { struct stat st; return stat(path, &st) == 0; }

static int install(const char *root, const char *source, long long size, const char *sha, char *err, size_t errcap) {
    progress_max = progress_calls = 0; last_done = 0; progress_monotonic = 1;
    LxModulesRequest req;
    memset(&req, 0, sizeof req);
    req.root = root; req.source = source; req.expected_size = size; req.expected_sha256 = sha;
    req.progress = test_progress; req.progress_user = NULL;
    req.cancel = test_cancel; req.cancel_user = NULL;
    req.free_space = test_free; req.free_user = NULL;
    req.reserve_bytes = 1024 * 1024;
    return lx_modules_install(&req, err, errcap);
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "--real")) {
        // Verify the production installer core against the real packaged modules input.
        char sha[65] = "";
        FILE *f = fopen(argv[2], "rb");
        if (!f) { perror(argv[2]); return 2; }
        fseek(f, 0, SEEK_END); long long size = ftell(f); rewind(f);
        LxSha256 ctx; lx_sha256_init(&ctx);
        unsigned char buf[65536]; size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) lx_sha256_update(&ctx, buf, n);
        fclose(f);
        unsigned char d[32]; lx_sha256_final(&ctx, d); lx_sha256_hex(d, sha);
        char err[256] = "";
        simulated_free = size + 8LL * 1024 * 1024;
        int rc = install(argv[3], argv[2], size, sha, err, sizeof err);
        if (rc != LX_MODULES_OK) { printf("FAIL real install rc=%d err=%s\n", rc, err); return 1; }
        char target[1024]; snprintf(target, sizeof target, "%s/jre/lib/modules", argv[3]);
        size_t tn; unsigned char *tb = read_file(target, &tn);
        if (!tb || (long long)tn != size) { printf("FAIL real target missing/size\n"); return 1; }
        char thex[65]; sha_hex(tb, tn, thex); free(tb);
        if (strcmp(thex, sha)) { printf("FAIL real target digest mismatch\n"); return 1; }
        printf("modules_real_test: PASS size=%lld sha256=%s\n", size, sha);
        return 0;
    }
    if (argc != 2) { fprintf(stderr, "usage: %s <temp-dir> | --real <modules> <dest-root>\n", argv[0]); return 2; }
    const char *base = argv[1];
    char src[1080], target[1080], part[1100], bak[1100], root[1024];
    mkdirs(base);
    const size_t payload_n = 2 * 1024 * 1024 + 12345;
    unsigned char *payload = malloc(payload_n);
    if (!payload) return 2;
    for (size_t i = 0; i < payload_n; i++) payload[i] = (unsigned char)((i * 131 + (i >> 7) * 17) & 255);
    char sha[65]; sha_hex(payload, payload_n, sha);

    // SHA-256 vector
    char vec[65]; sha_hex((const unsigned char *)"abc", 3, vec);
    CHECK(!strcmp(vec, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "SHA-256 abc vector");

    #define SETUP(name) do { \
        snprintf(root, sizeof root, "%s/%s", base, name); \
        mkdirs(root); \
        snprintf(src, sizeof src, "%s/payload.bin", root); \
        snprintf(target, sizeof target, "%s/jre/lib/modules", root); \
        snprintf(part, sizeof part, "%s.part", target); \
        snprintf(bak, sizeof bak, "%s.bak", target); \
        write_bytes(src, payload, payload_n); \
        simulated_free = 4LL * 1024 * 1024 * 1024; cancel_after = -1; \
    } while (0)
    char err[256];

    // 1 fresh install
    SETUP("fresh");
    int rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK, "fresh install returns OK");
    CHECK(exists(target), "fresh target exists");
    CHECK(!exists(part) && !exists(bak), "fresh no temp/backup left");
    CHECK(progress_calls > 1 && progress_monotonic && progress_max == (long long)payload_n, "fresh progress bounded/monotonic");
    size_t tn; unsigned char *tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "fresh target content matches");
    free(tb);

    // 2 second launch without rewriting (source absent proves offline reuse)
    struct stat st1, st2;
    stat(target, &st1);
    unlink(src);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    stat(target, &st2);
    CHECK(rc == LX_MODULES_OK, "reuse valid returns OK");
    CHECK(st1.st_ino == st2.st_ino && st1.st_mtime == st2.st_mtime && st1.st_size == st2.st_size, "reuse does not rewrite target");

    // 3 truncated target repair
    SETUP("truncated");
    write_bytes(target, payload, 1000);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK, "truncated repair OK");
    tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "truncated repaired content");
    free(tb);

    // 4 same-size corrupted target repair
    SETUP("samesize");
    unsigned char *corrupt = malloc(payload_n);
    memcpy(corrupt, payload, payload_n); corrupt[payload_n / 2] ^= 0x5a;
    write_bytes(target, corrupt, payload_n);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK, "same-size corruption repair OK");
    tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "same-size repaired content");
    free(tb);

    // 5 interrupted copy: verified .part promoted even with source gone
    SETUP("interrupted_part");
    write_bytes(part, payload, payload_n);
    unlink(src);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK, "verified partial promoted");
    CHECK(exists(target) && !exists(part), "partial moved to target");
    tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "promoted partial content");
    free(tb);

    // 6 stale truncated .part is discarded and reinstalled
    SETUP("stale_part");
    write_bytes(part, payload, 3333);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK && exists(target) && !exists(part), "stale partial handled");

    // 7 interrupted replacement: valid .bak restored when target absent
    SETUP("backup_recovery");
    write_bytes(bak, payload, payload_n);
    unlink(src);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK && exists(target) && !exists(bak), "backup restored");
    tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "restored backup content");
    free(tb);

    // 8 corrupt target plus partial interrupted copy repairs cleanly
    SETUP("corrupt_plus_part");
    write_bytes(target, corrupt, 4096);
    write_bytes(part, payload, 7777);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_OK && exists(target) && !exists(part) && !exists(bak), "corrupt+partial repaired");
    tb = read_file(target, &tn);
    CHECK(tb && tn == payload_n && !memcmp(tb, payload, payload_n), "corrupt+partial content");
    free(tb);

    // 9 insufficient storage: no placeholder or temp
    SETUP("nospace");
    simulated_free = 1024;
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_ERR_SPACE, "insufficient space rejected");
    CHECK(!exists(target) && !exists(part), "no placeholder on low space");
    simulated_free = 4LL * 1024 * 1024 * 1024;

    // 10 corrupt same-size source rejected (digest)
    SETUP("badsource");
    write_bytes(src, corrupt, payload_n);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_ERR_DIGEST, "corrupt payload digest rejected");
    CHECK(!exists(target) && !exists(part), "no placeholder on bad digest");

    // 11 truncated source rejected (size)
    SETUP("shortsource");
    write_bytes(src, payload, 100);
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_ERR_SIZE, "short payload rejected");
    CHECK(!exists(target) && !exists(part), "no placeholder on short payload");

    // 12 cancel mid-copy cleans temp and creates no target
    SETUP("cancel");
    cancel_after = 1024 * 1024;
    rc = install(root, src, (long long)payload_n, sha, err, sizeof err);
    CHECK(rc == LX_MODULES_ERR_CANCEL, "cancel returns cancel");
    CHECK(!exists(target) && !exists(part), "cancel cleans temp/no placeholder");

    free(corrupt); free(payload);
    printf(failures ? "modules_test: FAILED (%d)\n" : "modules_test: PASS (12 scenarios)\n", failures);
    return failures ? 1 : 0;
}
