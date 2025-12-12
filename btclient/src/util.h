// Miscellaneous helpers shared across modules.
#pragma once

#include <stdint.h>
#include <stddef.h>

uint64_t util_millis(void);
uint64_t util_now_sec(void);
void util_format_size(uint64_t bytes, char *out, size_t n);
void util_format_rate(uint64_t bytes_per_sec, char *out, size_t n);
void util_format_eta(uint64_t remaining_bytes, double rate_bytes_per_sec, char *out, size_t n);

int util_random_bytes(uint8_t *out, size_t len);

uint8_t *bitfield_alloc(size_t bits);
int bitfield_get(const uint8_t *bf, size_t idx);
void bitfield_set(uint8_t *bf, size_t idx);
size_t bitfield_count(const uint8_t *bf, size_t bits);

