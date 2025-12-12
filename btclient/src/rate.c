// Simple sliding window rates over a 10 second window.
#include "rate.h"
#include <stddef.h>

#define WINDOW_MS 10000

void rate_init(rate_counter *r, uint64_t now_ms) {
    r->window_bytes = 0;
    r->window_start_ms = now_ms;
    r->total = 0;
}

void rate_add(rate_counter *r, uint64_t now_ms, size_t bytes) {
    if (now_ms - r->window_start_ms > WINDOW_MS) {
        r->window_bytes = 0;
        r->window_start_ms = now_ms;
    }
    r->window_bytes += bytes;
    r->total += bytes;
}

double rate_get(const rate_counter *r, uint64_t now_ms) {
    uint64_t delta = now_ms - r->window_start_ms;
    if (delta == 0) return 0.0;
    double sec = delta / 1000.0;
    return r->window_bytes / sec;
}
