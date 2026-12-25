#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} LxSha256;

void lx_sha256_init(LxSha256 *ctx);
void lx_sha256_update(LxSha256 *ctx, const void *data, size_t len);
void lx_sha256_final(LxSha256 *ctx, uint8_t out[32]);
void lx_sha256_hex(const uint8_t digest[32], char out[65]);
