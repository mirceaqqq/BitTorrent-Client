// Implements simple choking/unchoking with optimistic slot.
#include "scheduler.h"
#include "peer.h"
#include "util.h"

#include <stdlib.h>

static int cmp_peer(const void *a, const void *b) {
    const struct peer *pa = *(struct peer *const *)a;
    const struct peer *pb = *(struct peer *const *)b;
    double ra = peer_download_rate(pa);
    double rb = peer_download_rate(pb);
    if (ra < rb) return 1;
    if (ra > rb) return -1;
    return 0;
}

void scheduler_init(scheduler *s, uint64_t now_ms, int max_unchoked) {
    s->last_opt_ms = now_ms;
    s->max_unchoked = max_unchoked;
}

void scheduler_tick(scheduler *s, struct peer **peers, size_t count, uint64_t now_ms) {
    struct peer **eligible = calloc(count, sizeof(struct peer *));
    size_t ecount = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!peer_is_connected(peers[i])) continue;
        if (peer_is_interested(peers[i])) eligible[ecount++] = peers[i];
    }
    qsort(eligible, ecount, sizeof(struct peer *), cmp_peer);
    for (size_t i = 0; i < ecount; ++i) {
        if ((int)i < s->max_unchoked) peer_set_choke(eligible[i], 0);
        else peer_set_choke(eligible[i], 1);
    }
    // optimistic unchoke every 30s
    if (now_ms - s->last_opt_ms > 30000) {
        struct peer *choice = NULL;
        for (size_t i = 0; i < ecount; ++i) {
            if (peer_is_choked(eligible[i])) { choice = eligible[i]; break; }
        }
        if (choice) {
            peer_set_choke(choice, 0);
            s->last_opt_ms = now_ms;
        }
    }
    free(eligible);
}

