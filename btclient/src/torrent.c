// Loading .torrent files, computing info-hash, and flattening file layout.
#include "torrent.h"
#include "sha1.h"
#include "log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static int read_file(const char *path, uint8_t **data, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    struct stat st;
    if (fstat(fileno(f), &st) != 0) { fclose(f); return -1; }
    *len = (size_t)st.st_size;
    *data = malloc(*len);
    if (!*data) { fclose(f); return -1; }
    if (fread(*data, 1, *len, f) != *len) { free(*data); fclose(f); return -1; }
    fclose(f);
    return 0;
}

static int parse_files(bencode *info, torrent *t) {
    bencode *files = bencode_dict_get(info, "files");
    if (!files) return 0;
    if (files->type != BENCODE_LIST) return -1;
    t->is_multi = 1;
    t->file_count = files->v.list.len;
    t->files = calloc(t->file_count, sizeof(torrent_file));
    if (!t->files) return -1;
    uint64_t offset = 0;
    for (size_t i = 0; i < files->v.list.len; ++i) {
        bencode *f = files->v.list.values[i];
        if (f->type != BENCODE_DICT) return -1;
        bencode *len = bencode_dict_get(f, "length");
        bencode *path = bencode_dict_get(f, "path");
        if (!len || len->type != BENCODE_INT || !path || path->type != BENCODE_LIST) return -1;
        size_t path_len = 0;
        for (size_t j = 0; j < path->v.list.len; ++j) path_len += path->v.list.values[j]->v.str.len + 1;
        char *p = malloc(path_len + 1);
        if (!p) return -1;
        p[0] = 0;
        for (size_t j = 0; j < path->v.list.len; ++j) {
            bencode *seg = path->v.list.values[j];
            strncat(p, (char *)seg->v.str.s, seg->v.str.len);
            if (j + 1 < path->v.list.len) strcat(p, "/");
        }
        t->files[i].path = p;
        t->files[i].length = (uint64_t)len->v.i;
        t->files[i].offset = offset;
        offset += t->files[i].length;
    }
    t->total_length = offset;
    return 0;
}

int torrent_load(const char *path, torrent *t) {
    memset(t, 0, sizeof(*t));
    uint8_t *buf = NULL;
    size_t len = 0;
    if (read_file(path, &buf, &len) != 0) {
        log_msg(LOG_ERROR, "Failed to read torrent: %s", path);
        return -1;
    }
    bencode *root = NULL;
    if (bencode_parse(buf, len, &root) != 0) {
        log_msg(LOG_ERROR, "Invalid bencode in torrent");
        free(buf);
        return -1;
    }
    if (root->type != BENCODE_DICT) { log_msg(LOG_ERROR, "Torrent root not dict"); bencode_free(root); free(buf); return -1; }

    bencode *announce = bencode_dict_get(root, "announce");
    if (announce && announce->type == BENCODE_STR) {
        t->announce = strndup((char *)announce->v.str.s, announce->v.str.len);
    }
    bencode *alist = bencode_dict_get(root, "announce-list");
    if (alist && alist->type == BENCODE_LIST) {
        t->announce_list_len = alist->v.list.len;
        t->announce_list = calloc(t->announce_list_len, sizeof(char *));
        for (size_t i = 0; i < alist->v.list.len; ++i) {
            bencode *tier = alist->v.list.values[i];
            if (tier->type != BENCODE_LIST || tier->v.list.len == 0) continue;
            bencode *u = tier->v.list.values[0];
            if (u->type == BENCODE_STR)
                t->announce_list[i] = strndup((char *)u->v.str.s, u->v.str.len);
        }
    }

    bencode *info = bencode_dict_get(root, "info");
    if (!info || info->type != BENCODE_DICT) { log_msg(LOG_ERROR, "Missing info dict"); bencode_free(root); free(buf); return -1; }
    t->info_start = info->start;
    t->info_len = info->end - info->start;
    sha1_bytes(buf + t->info_start, t->info_len, t->info_hash);

    bencode *name = bencode_dict_get(info, "name");
    if (name && name->type == BENCODE_STR) t->name = strndup((char *)name->v.str.s, name->v.str.len);
    bencode *plen = bencode_dict_get(info, "piece length");
    if (!plen || plen->type != BENCODE_INT) { log_msg(LOG_ERROR, "Missing piece length"); bencode_free(root); free(buf); return -1; }
    t->piece_length = (int)plen->v.i;
    bencode *pieces = bencode_dict_get(info, "pieces");
    if (!pieces || pieces->type != BENCODE_STR || pieces->v.str.len % 20 != 0) { log_msg(LOG_ERROR, "Invalid pieces"); bencode_free(root); free(buf); return -1; }
    t->piece_count = pieces->v.str.len / 20;
    t->pieces = malloc(pieces->v.str.len);
    if (!t->pieces) { bencode_free(root); free(buf); return -1; }
    memcpy(t->pieces, pieces->v.str.s, pieces->v.str.len);

    bencode *length = bencode_dict_get(info, "length");
    if (length && length->type == BENCODE_INT) {
        t->total_length = (uint64_t)length->v.i;
        t->is_multi = 0;
        t->file_count = 1;
        t->files = calloc(1, sizeof(torrent_file));
        if (!t->files) { bencode_free(root); free(buf); return -1; }
        t->files[0].path = strdup(t->name ? t->name : "download.bin");
        t->files[0].length = t->total_length;
        t->files[0].offset = 0;
    } else {
        if (parse_files(info, t) != 0) { bencode_free(root); free(buf); return -1; }
    }

    if (t->piece_count == 0 || t->piece_length <= 0) { log_msg(LOG_ERROR, "Invalid piece count/length"); bencode_free(root); free(buf); return -1; }
    if (t->total_length == 0) { log_msg(LOG_ERROR, "Zero length torrent"); bencode_free(root); free(buf); return -1; }
    if (!t->announce && t->announce_list_len == 0) { log_msg(LOG_WARN, "No announce URL"); }

    bencode_free(root);
    free(buf);
    return 0;
}

void torrent_free(torrent *t) {
    if (!t) return;
    free(t->name);
    free(t->announce);
    for (size_t i = 0; i < t->announce_list_len; ++i) free(t->announce_list[i]);
    free(t->announce_list);
    free(t->pieces);
    for (size_t i = 0; i < t->file_count; ++i) free(t->files[i].path);
    free(t->files);
}

