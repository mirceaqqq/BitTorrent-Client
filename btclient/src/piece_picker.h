// Rarest-first piece selection with basic endgame handling.
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    size_t pieces;
    uint64_t total_length;
    int piece_length;
    int block_length;
    uint32_t *availability;
    uint8_t *complete; // bitfield of completed pieces
    struct piece_state {
        uint8_t *requested;
        uint8_t *received;
        int blocks;
    } *state;
} piece_picker;

int piece_picker_init(piece_picker *p, size_t pieces, uint64_t total_length, int piece_length, int block_length, const uint8_t *completed_bitfield);
void piece_picker_free(piece_picker *p);

void piece_picker_add_bitfield(piece_picker *p, const uint8_t *bf, size_t bits);
void piece_picker_add_have(piece_picker *p, size_t piece);

int piece_picker_next(piece_picker *p, size_t *piece, size_t *offset, size_t *len, int endgame);
void piece_picker_mark_requested(piece_picker *p, size_t piece, size_t offset);
int piece_picker_block_done(piece_picker *p, size_t piece, size_t offset);
void piece_picker_reset_piece(piece_picker *p, size_t piece);
int piece_picker_is_complete(piece_picker *p, size_t piece);
void piece_picker_mark_complete(piece_picker *p, size_t piece);

size_t piece_picker_remaining(const piece_picker *p);
