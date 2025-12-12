#include "../src/piece_picker.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    piece_picker p;
    uint8_t completed[1] = {0};
    // 3 pieces, each single block when block_len == piece_len
    if (piece_picker_init(&p, 3, 12288, 4096, 4096, completed) != 0) return 1;
    uint8_t bf[1] = {0xE0}; // peer has pieces 0,1,2
    piece_picker_add_bitfield(&p, bf, 3);
    size_t piece, off, len;
    if (piece_picker_next(&p, &piece, &off, &len, 0) != 0) return 1;
    if (piece != 0) { fprintf(stderr, "expected piece 0 got %zu\n", piece); return 1; }
    piece_picker_mark_requested(&p, piece, off);
    if (piece_picker_block_done(&p, piece, off) != 1) { fprintf(stderr, "block completion failed\n"); return 1; }
    piece_picker_mark_complete(&p, piece);
    if (!piece_picker_is_complete(&p, piece)) { fprintf(stderr, "mark complete failed\n"); return 1; }
    piece_picker_free(&p);
    printf("piece picker tests passed\n");
    return 0;
}
