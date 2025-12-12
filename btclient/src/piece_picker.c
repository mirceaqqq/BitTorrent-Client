// Keeps track of piece availability and outstanding block requests.
#include "piece_picker.h"
#include "util.h"
#include "peer_wire.h"

#include <stdlib.h>
#include <string.h>

static int piece_block_count(const piece_picker *p, size_t piece) {
    uint64_t start = (uint64_t)piece * p->piece_length;
    uint64_t remaining = p->total_length - start;
    uint64_t len = remaining < (uint64_t)p->piece_length ? remaining : (uint64_t)p->piece_length;
    return (int)((len + p->block_length - 1) / p->block_length);
}

int piece_picker_init(piece_picker *p, size_t pieces, uint64_t total_length, int piece_length, int block_length, const uint8_t *completed_bitfield) {
    memset(p, 0, sizeof(*p));
    p->pieces = pieces;
    p->total_length = total_length;
    p->piece_length = piece_length;
    p->block_length = block_length;
    p->availability = calloc(pieces, sizeof(uint32_t));
    p->complete = bitfield_alloc(pieces);
    p->state = calloc(pieces, sizeof(*p->state));
    if (!p->availability || !p->complete || !p->state) return -1;
    if (completed_bitfield) {
        size_t bytes = (pieces + 7) / 8;
        memcpy(p->complete, completed_bitfield, bytes);
    }
    return 0;
}

void piece_picker_free(piece_picker *p) {
    if (!p) return;
    for (size_t i = 0; i < p->pieces; ++i) {
        free(p->state[i].requested);
        free(p->state[i].received);
    }
    free(p->state);
    free(p->availability);
    free(p->complete);
}

void piece_picker_add_bitfield(piece_picker *p, const uint8_t *bf, size_t bits) {
    if (!bf) return;
    for (size_t i = 0; i < bits && i < p->pieces; ++i) if (bitfield_get(bf, i)) p->availability[i]++;
}

void piece_picker_add_have(piece_picker *p, size_t piece) {
    if (piece < p->pieces) p->availability[piece]++;
}

static struct piece_state *ensure_state(piece_picker *p, size_t piece) {
    struct piece_state *s = &p->state[piece];
    if (s->blocks == 0) {
        s->blocks = piece_block_count(p, piece);
        s->requested = calloc(s->blocks, 1);
        s->received = calloc(s->blocks, 1);
    }
    return s;
}

static int all_received(const struct piece_state *s) {
    for (int i = 0; i < s->blocks; ++i) if (!s->received[i]) return 0;
    return 1;
}

int piece_picker_is_complete(piece_picker *p, size_t piece) {
    return bitfield_get(p->complete, piece);
}

size_t piece_picker_remaining(const piece_picker *p) {
    size_t done = bitfield_count(p->complete, p->pieces);
    return p->pieces - done;
}

int piece_picker_next(piece_picker *p, size_t *piece, size_t *offset, size_t *len, int endgame) {
    uint32_t best_avail = UINT32_MAX;
    ssize_t best_piece = -1;
    for (size_t i = 0; i < p->pieces; ++i) {
        if (bitfield_get(p->complete, i)) continue;
        uint32_t av = p->availability[i];
        if (av == 0) continue;
        if (av < best_avail) { best_avail = av; best_piece = (ssize_t)i; }
    }
    if (best_piece < 0) return -1;
    struct piece_state *s = ensure_state(p, (size_t)best_piece);
    for (int b = 0; b < s->blocks; ++b) {
        int already_req = s->requested[b];
        int have = s->received[b];
        if (have) continue;
        if (already_req && !endgame) continue;
        size_t off = (size_t)b * p->block_length;
        uint64_t start = (uint64_t)best_piece * p->piece_length + off;
        uint64_t remain = p->total_length - start;
        size_t blk_len = remain < (uint64_t)p->block_length ? (size_t)remain : (size_t)p->block_length;
        *piece = (size_t)best_piece;
        *offset = off;
        *len = blk_len;
        return 0;
    }
    return -1;
}

void piece_picker_mark_requested(piece_picker *p, size_t piece, size_t offset) {
    struct piece_state *s = ensure_state(p, piece);
    int idx = (int)(offset / p->block_length);
    if (idx >= 0 && idx < s->blocks) s->requested[idx] = 1;
}

int piece_picker_block_done(piece_picker *p, size_t piece, size_t offset) {
    struct piece_state *s = ensure_state(p, piece);
    int idx = (int)(offset / p->block_length);
    if (idx >= 0 && idx < s->blocks) s->received[idx] = 1;
    return all_received(s) ? 1 : 0;
}

void piece_picker_reset_piece(piece_picker *p, size_t piece) {
    struct piece_state *s = &p->state[piece];
    free(s->requested);
    free(s->received);
    s->requested = s->received = NULL;
    s->blocks = 0;
    size_t byte = piece / 8;
    uint8_t mask = 1 << (7 - (piece % 8));
    p->complete[byte] &= ~mask;
}

void piece_picker_mark_complete(piece_picker *p, size_t piece) {
    bitfield_set(p->complete, piece);
}
