// Torrent metadata loading and info-hash computation.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "bencode.h"

typedef struct {
    char *path;
    uint64_t length;
    uint64_t offset; // offset in output stream
} torrent_file;

typedef struct {
    char *name;
    char *announce;
    char **announce_list;
    size_t announce_list_len;

    int piece_length;
    size_t piece_count;
    uint8_t *pieces; // concatenated 20-byte SHA-1 values

    int is_multi;
    torrent_file *files;
    size_t file_count;
    uint64_t total_length;

    size_t info_start; // raw offsets inside .torrent buffer
    size_t info_len;
    uint8_t info_hash[20];
} torrent;

int torrent_load(const char *path, torrent *t);
void torrent_free(torrent *t);

