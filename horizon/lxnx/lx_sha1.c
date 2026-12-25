// Small self-contained SHA-1 used to verify Mojang metadata/client/library downloads on Horizon
// (and in host tests) without adding another crypto dependency.
#include "lx_sha1.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

static void sha1_transform(LxSha1 *ctx, const uint8_t data[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)data[i * 4] << 24) | ((uint32_t)data[i * 4 + 1] << 16) |
               ((uint32_t)data[i * 4 + 2] << 8) | data[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3], e = ctx->state[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5a827999u; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; }
        else { f = b ^ c ^ d; k = 0xca62c1d6u; }
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d; ctx->state[4] += e;
}

void lx_sha1_init(LxSha1 *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x67452301u; ctx->state[1] = 0xefcdab89u;
    ctx->state[2] = 0x98badcfeu; ctx->state[3] = 0x10325476u;
    ctx->state[4] = 0xc3d2e1f0u;
}

void lx_sha1_update(LxSha1 *ctx, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        ctx->data[ctx->datalen++] = p[i];
        if (ctx->datalen == 64) {
            sha1_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

void lx_sha1_final(LxSha1 *ctx, uint8_t out[20]) {
    size_t i = ctx->datalen;
    ctx->data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        sha1_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;
    uint64_t bits = ctx->bitlen + (uint64_t)ctx->datalen * 8;
    for (int k = 0; k < 8; k++) ctx->data[63 - k] = (uint8_t)(bits >> (k * 8));
    sha1_transform(ctx, ctx->data);
    for (int k = 0; k < 5; k++) {
        out[k * 4] = (uint8_t)(ctx->state[k] >> 24);
        out[k * 4 + 1] = (uint8_t)(ctx->state[k] >> 16);
        out[k * 4 + 2] = (uint8_t)(ctx->state[k] >> 8);
        out[k * 4 + 3] = (uint8_t)ctx->state[k];
    }
}

void lx_sha1_hex(const uint8_t digest[20], char out[41]) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 20; i++) {
        out[i * 2] = hex[digest[i] >> 4];
        out[i * 2 + 1] = hex[digest[i] & 15];
    }
    out[40] = 0;
}

int lx_sha1_file(const char *path, long long expected_size, char out_hex[41]) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    const size_t chunk = 64 * 1024;
    unsigned char *buf = malloc(chunk);
    if (!buf) { fclose(f); return -1; }
    LxSha1 ctx;
    lx_sha1_init(&ctx);
    long long total = 0;
    size_t n;
    while ((n = fread(buf, 1, chunk, f)) > 0) {
        total += (long long)n;
        lx_sha1_update(&ctx, buf, n);
    }
    int bad = ferror(f);
    free(buf);
    if (fclose(f) != 0) bad = 1;
    if (bad || (expected_size >= 0 && total != expected_size)) return -1;
    unsigned char digest[20];
    lx_sha1_final(&ctx, digest);
    lx_sha1_hex(digest, out_hex);
    return 0;
}
