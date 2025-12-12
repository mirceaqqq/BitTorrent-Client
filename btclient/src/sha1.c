// Straightforward SHA-1, derived from the FIPS 180-4 specification.
#include "sha1.h"

#include <string.h>

static uint32_t rol(uint32_t v, int bits) { return (v << bits) | (v >> (32 - bits)); }

static void process_block(sha1_ctx *ctx, const uint8_t blk[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)blk[4 * i] << 24) | ((uint32_t)blk[4 * i + 1] << 16) |
               ((uint32_t)blk[4 * i + 2] << 8) | ((uint32_t)blk[4 * i + 3]);
    }
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    uint32_t a = ctx->h[0], b = ctx->h[1], c = ctx->h[2], d = ctx->h[3], e = ctx->h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        uint32_t temp = rol(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rol(b, 30);
        b = a;
        a = temp;
    }
    ctx->h[0] += a;
    ctx->h[1] += b;
    ctx->h[2] += c;
    ctx->h[3] += d;
    ctx->h[4] += e;
}

void sha1_init(sha1_ctx *ctx) {
    ctx->h[0] = 0x67452301;
    ctx->h[1] = 0xEFCDAB89;
    ctx->h[2] = 0x98BADCFE;
    ctx->h[3] = 0x10325476;
    ctx->h[4] = 0xC3D2E1F0;
    ctx->len = 0;
    ctx->buf_len = 0;
}

void sha1_update(sha1_ctx *ctx, const uint8_t *data, size_t len) {
    ctx->len += (uint64_t)len * 8;
    while (len > 0) {
        size_t to_copy = 64 - ctx->buf_len;
        if (to_copy > len) to_copy = len;
        memcpy(ctx->buf + ctx->buf_len, data, to_copy);
        ctx->buf_len += to_copy;
        data += to_copy;
        len -= to_copy;
        if (ctx->buf_len == 64) {
            process_block(ctx, ctx->buf);
            ctx->buf_len = 0;
        }
    }
}

void sha1_final(sha1_ctx *ctx, uint8_t out[20]) {
    ctx->buf[ctx->buf_len++] = 0x80;
    if (ctx->buf_len > 56) {
        while (ctx->buf_len < 64) ctx->buf[ctx->buf_len++] = 0;
        process_block(ctx, ctx->buf);
        ctx->buf_len = 0;
    }
    while (ctx->buf_len < 56) ctx->buf[ctx->buf_len++] = 0;
    for (int i = 7; i >= 0; --i) {
        ctx->buf[ctx->buf_len++] = (ctx->len >> (i * 8)) & 0xFF;
    }
    process_block(ctx, ctx->buf);
    for (int i = 0; i < 5; ++i) {
        out[4 * i] = (ctx->h[i] >> 24) & 0xFF;
        out[4 * i + 1] = (ctx->h[i] >> 16) & 0xFF;
        out[4 * i + 2] = (ctx->h[i] >> 8) & 0xFF;
        out[4 * i + 3] = ctx->h[i] & 0xFF;
    }
}

void sha1_bytes(const uint8_t *data, size_t len, uint8_t out[20]) {
    sha1_ctx ctx;
    sha1_init(&ctx);
    sha1_update(&ctx, data, len);
    sha1_final(&ctx, out);
}

