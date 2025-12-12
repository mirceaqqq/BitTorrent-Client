// Sliding window rate estimator for upload/download speeds.
#pragma once

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint64_t window_bytes;
    uint64_t window_start_ms;
    uint64_t total;
} rate_counter;

void rate_init(rate_counter *r, uint64_t now_ms);
void rate_add(rate_counter *r, uint64_t now_ms, size_t bytes);
double rate_get(const rate_counter *r, uint64_t now_ms);
