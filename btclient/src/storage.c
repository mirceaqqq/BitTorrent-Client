// Writes torrent data to disk and keeps a resumeable bitfield state.
#include "storage.h"
#include "util.h"
#include "log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>

static int mkdir_p(const char *path) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return 0;
    if (tmp[len - 1] == '/') tmp[len - 1] = 0;
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    return mkdir(tmp, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

static char *join_path(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    char *p = malloc(la + lb + 2);
    if (!p) return NULL;
    strcpy(p, a);
    if (la && a[la - 1] != '/') strcat(p, "/");
    strcat(p, b);
    return p;
}

static int open_files(storage *st) {
    st->file_count = st->tor->file_count;
    st->files = calloc(st->file_count, sizeof(storage_file));
    if (!st->files) return -1;
    for (size_t i = 0; i < st->file_count; ++i) {
        char *p = join_path(st->save_dir, st->tor->files[i].path);
        if (!p) return -1;
        char *slash = strrchr(p, '/');
        if (slash) {
            *slash = 0;
            mkdir_p(p);
            *slash = '/';
        }
        int fd = open(p, O_RDWR | O_CREAT, 0644);
        if (fd < 0) { log_msg(LOG_ERROR, "open %s: %s", p, strerror(errno)); free(p); return -1; }
        if (ftruncate(fd, (off_t)st->tor->files[i].length) != 0) {
            log_msg(LOG_WARN, "ftruncate failed for %s: %s", p, strerror(errno));
        }
        st->files[i].fd = fd;
        st->files[i].path = p;
        st->files[i].length = st->tor->files[i].length;
        st->files[i].offset = st->tor->files[i].offset;
    }
    return 0;
}

static char *state_file_path(const char *save_dir, const torrent *tor) {
    const char *name = tor->name ? tor->name : "download";
    char *tmp = join_path(save_dir, name);
    if (!tmp) return NULL;
    size_t len = strlen(tmp);
    char *p = malloc(len + 7);
    if (!p) { free(tmp); return NULL; }
    sprintf(p, "%s.state", tmp);
    free(tmp);
    return p;
}

static int save_state(storage *st) {
    FILE *f = fopen(st->state_path, "wb");
    if (!f) { log_msg(LOG_ERROR, "open state file: %s", strerror(errno)); return -1; }
    fwrite("BTST1", 1, 5, f);
    fwrite(st->tor->info_hash, 1, 20, f);
    uint32_t pc = (uint32_t)st->tor->piece_count;
    uint32_t pl = (uint32_t)st->tor->piece_length;
    uint64_t tl = st->tor->total_length;
    fwrite(&pc, 4, 1, f);
    fwrite(&pl, 4, 1, f);
    fwrite(&tl, 8, 1, f);
    size_t bytes = (st->pieces + 7) / 8;
    fwrite(st->bitfield, 1, bytes, f);
    fclose(f);
    st->dirty = 0;
    return 0;
}

static int load_state(storage *st) {
    FILE *f = fopen(st->state_path, "rb");
    if (!f) return -1;
    char magic[5];
    if (fread(magic, 1, 5, f) != 5 || memcmp(magic, "BTST1", 5) != 0) { fclose(f); return -1; }
    uint8_t hash[20];
    if (fread(hash, 1, 20, f) != 20 || memcmp(hash, st->tor->info_hash, 20) != 0) { fclose(f); return -1; }
    uint32_t pc, pl;
    uint64_t tl;
    if (fread(&pc, 4, 1, f) != 1 || fread(&pl, 4, 1, f) != 1 || fread(&tl, 8, 1, f) != 1) { fclose(f); return -1; }
    if (pc != st->tor->piece_count || pl != (uint32_t)st->tor->piece_length || tl != st->tor->total_length) { fclose(f); return -1; }
    size_t bytes = (st->pieces + 7) / 8;
    if (fread(st->bitfield, 1, bytes, f) != bytes) { fclose(f); return -1; }
    fclose(f);
    return 0;
}

int storage_init(storage *st, const torrent *tor, const char *save_dir) {
    memset(st, 0, sizeof(*st));
    st->tor = tor;
    st->pieces = tor->piece_count;
    st->bitfield = bitfield_alloc(st->pieces);
    if (!st->bitfield) return -1;
    st->save_dir = strdup(save_dir);
    st->state_path = state_file_path(save_dir, tor);
    if (!st->save_dir || !st->state_path) return -1;
    if (open_files(st) != 0) return -1;
    load_state(st);
    return 0;
}

static int rw_block(storage *st, size_t piece, size_t offset, uint8_t *data, size_t len, int write_mode) {
    uint64_t global = (uint64_t)piece * (uint64_t)st->tor->piece_length + offset;
    if (global + len > st->tor->total_length) return -1;
    size_t remaining = len;
    while (remaining > 0) {
        storage_file *f = NULL;
        for (size_t i = 0; i < st->file_count; ++i) {
            if (global >= st->files[i].offset && global < st->files[i].offset + st->files[i].length) {
                f = &st->files[i];
                break;
            }
        }
        if (!f) return -1;
        uint64_t inside = global - f->offset;
        size_t chunk = remaining;
        if (inside + chunk > f->length) chunk = (size_t)(f->length - inside);
        ssize_t r;
        if (write_mode) {
            r = pwrite(f->fd, data + (len - remaining), chunk, (off_t)inside);
        } else {
            r = pread(f->fd, data + (len - remaining), chunk, (off_t)inside);
        }
        if (r < 0 || (size_t)r != chunk) {
            log_msg(LOG_ERROR, "%s at offset %llu: %s", write_mode ? "write" : "read",
                    (unsigned long long)inside, strerror(errno));
            return -1;
        }
        remaining -= chunk;
        global += chunk;
    }
    return 0;
}

int storage_write_block(storage *st, size_t piece, size_t offset, const uint8_t *data, size_t len) {
    return rw_block(st, piece, offset, (uint8_t *)data, len, 1);
}

int storage_read_block(storage *st, size_t piece, size_t offset, uint8_t *data, size_t len) {
    return rw_block(st, piece, offset, data, len, 0);
}

int storage_mark_complete(storage *st, size_t piece) {
    bitfield_set(st->bitfield, piece);
    st->dirty = 1;
    return save_state(st);
}

size_t storage_completed_pieces(const storage *st) {
    return bitfield_count(st->bitfield, st->pieces);
}

const uint8_t *storage_bitfield(const storage *st) {
    return st->bitfield;
}

void storage_close(storage *st) {
    if (!st) return;
    if (st->dirty) save_state(st);
    for (size_t i = 0; i < st->file_count; ++i) {
        if (st->files[i].fd >= 0) close(st->files[i].fd);
        free(st->files[i].path);
    }
    free(st->files);
    free(st->bitfield);
    free(st->save_dir);
    free(st->state_path);
}

