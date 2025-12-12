// Disk storage, piece persistence, and resume handling.
#pragma once

#include <stdint.h>
#include <stddef.h>

#include "torrent.h"

typedef struct {
    int fd;
    char *path;
    uint64_t length;
    uint64_t offset;
} storage_file;

typedef struct {
    const torrent *tor;
    storage_file *files;
    size_t file_count;
    char *save_dir;
    char *state_path;
    uint8_t *bitfield; // completed pieces
    size_t pieces;
    int dirty;
} storage;

int storage_init(storage *st, const torrent *tor, const char *save_dir);
void storage_close(storage *st);
int storage_write_block(storage *st, size_t piece, size_t offset, const uint8_t *data, size_t len);
int storage_read_block(storage *st, size_t piece, size_t offset, uint8_t *data, size_t len);
int storage_mark_complete(storage *st, size_t piece);
size_t storage_completed_pieces(const storage *st);
const uint8_t *storage_bitfield(const storage *st);

