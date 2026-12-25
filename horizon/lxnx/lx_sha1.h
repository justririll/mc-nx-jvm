#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[5];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} LxSha1;

void lx_sha1_init(LxSha1 *ctx);
void lx_sha1_update(LxSha1 *ctx, const void *data, size_t len);
void lx_sha1_final(LxSha1 *ctx, uint8_t out[20]);
void lx_sha1_hex(const uint8_t digest[20], char out[41]);

// Streaming file digest (bounded 64 KiB buffer). Returns 0 on success.
int lx_sha1_file(const char *path, long long expected_size, char out_hex[41]);
