// Utility functions for time, formatting, randomness, and bitfields.
#include "util.h"

#include <time.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/random.h>

uint64_t util_millis(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull;
}

uint64_t util_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec;
}

static void format_units(uint64_t v, const char **suffix, double *num) {
    static const char *suf[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    int i = 0;
    double d = (double)v;
    while (d >= 1024.0 && i < 4) {
        d /= 1024.0;
        i++;
    }
    *suffix = suf[i];
    *num = d;
}

void util_format_size(uint64_t bytes, char *out, size_t n) {
    const char *s;
    double v;
    format_units(bytes, &s, &v);
    snprintf(out, n, "%.1f %s", v, s);
}

void util_format_rate(uint64_t bytes_per_sec, char *out, size_t n) {
    const char *s;
    double v;
    format_units(bytes_per_sec, &s, &v);
    snprintf(out, n, "%.1f %s/s", v, s);
}

void util_format_eta(uint64_t remaining_bytes, double rate_bytes_per_sec, char *out, size_t n) {
    if (rate_bytes_per_sec <= 1e-3) {
        snprintf(out, n, "inf");
        return;
    }
    uint64_t seconds = (uint64_t)(remaining_bytes / rate_bytes_per_sec);
    uint64_t h = seconds / 3600;
    uint64_t m = (seconds % 3600) / 60;
    uint64_t s = seconds % 60;
    if (h > 0) snprintf(out, n, "%lluh %llum %llus", (unsigned long long)h, (unsigned long long)m, (unsigned long long)s);
    else if (m > 0) snprintf(out, n, "%llum %llus", (unsigned long long)m, (unsigned long long)s);
    else snprintf(out, n, "%llus", (unsigned long long)s);
}

int util_random_bytes(uint8_t *out, size_t len) {
    ssize_t r = getrandom(out, len, 0);
    if (r == (ssize_t)len) return 0;
    srand((unsigned int)util_millis());
    for (size_t i = 0; i < len; ++i) out[i] = rand() & 0xFF;
    return -1;
}

uint8_t *bitfield_alloc(size_t bits) {
    size_t bytes = (bits + 7) / 8;
    uint8_t *bf = calloc(bytes, 1);
    return bf;
}

int bitfield_get(const uint8_t *bf, size_t idx) {
    size_t byte = idx / 8;
    uint8_t mask = 1 << (7 - (idx % 8));
    return (bf[byte] & mask) != 0;
}

void bitfield_set(uint8_t *bf, size_t idx) {
    size_t byte = idx / 8;
    uint8_t mask = 1 << (7 - (idx % 8));
    bf[byte] |= mask;
}

size_t bitfield_count(const uint8_t *bf, size_t bits) {
    size_t bytes = (bits + 7) / 8;
    size_t count = 0;
    for (size_t i = 0; i < bytes; ++i) {
        uint8_t b = bf[i];
        for (int j = 0; j < 8; ++j) count += (b >> j) & 1;
    }
    if (bits % 8) {
        size_t extra = 8 - (bits % 8);
        uint8_t mask = (1 << extra) - 1;
        count -= (bf[bytes - 1] & mask);
    }
    return count;
}

