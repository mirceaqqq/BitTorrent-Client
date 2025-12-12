// Choke/unchoke scheduler with optimistic unchoke.
#pragma once

#include <stddef.h>
#include <stdint.h>

struct peer;

typedef struct {
    uint64_t last_opt_ms;
    int max_unchoked;
} scheduler;

void scheduler_init(scheduler *s, uint64_t now_ms, int max_unchoked);
void scheduler_tick(scheduler *s, struct peer **peers, size_t count, uint64_t now_ms);

