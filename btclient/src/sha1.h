// SHA-1 implementation in pure C.
#pragma once

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t h[5];
    uint64_t len;   // total length in bits
    uint8_t buf[64];
    size_t buf_len;
} sha1_ctx;

void sha1_init(sha1_ctx *ctx);
void sha1_update(sha1_ctx *ctx, const uint8_t *data, size_t len);
void sha1_final(sha1_ctx *ctx, uint8_t out[20]);
void sha1_bytes(const uint8_t *data, size_t len, uint8_t out[20]);

