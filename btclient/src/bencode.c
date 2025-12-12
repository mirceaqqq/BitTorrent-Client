// Minimal bencode parser/encoder with bounds checks.
#include "bencode.h"
#include "log.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_DEPTH 256

static int ensure_remaining(size_t pos, size_t need, size_t len) {
    return (pos + need <= len) ? 0 : -1;
}

static bencode *alloc_obj(void) {
    bencode *o = calloc(1, sizeof(bencode));
    return o;
}

static int parse_internal(const uint8_t *data, size_t len, size_t *pos, bencode **out, int depth);

static int parse_int(const uint8_t *data, size_t len, size_t *pos, bencode **out) {
    size_t start = *pos;
    if (data[*pos] != 'i') return -1;
    (*pos)++;
    int negative = 0;
    if (*pos < len && data[*pos] == '-') { negative = 1; (*pos)++; }
    if (*pos >= len || !isdigit(data[*pos])) return -1;
    int64_t val = 0;
    while (*pos < len && data[*pos] != 'e') {
        if (!isdigit(data[*pos])) return -1;
        val = val * 10 + (data[*pos] - '0');
        (*pos)++;
    }
    if (*pos >= len || data[*pos] != 'e') return -1;
    (*pos)++;
    if (negative) val = -val;
    bencode *o = alloc_obj();
    if (!o) return -1;
    o->type = BENCODE_INT;
    o->v.i = val;
    o->start = start;
    o->end = *pos;
    *out = o;
    return 0;
}

static int parse_str(const uint8_t *data, size_t len, size_t *pos, bencode **out) {
    size_t start = *pos;
    size_t num = 0;
    if (*pos >= len || !isdigit(data[*pos])) return -1;
    while (*pos < len && data[*pos] != ':') {
        if (!isdigit(data[*pos])) return -1;
        num = num * 10 + (data[*pos] - '0');
        (*pos)++;
    }
    if (*pos >= len || data[*pos] != ':') return -1;
    (*pos)++;
    if (ensure_remaining(*pos, num, len) != 0) return -1;
    bencode *o = alloc_obj();
    if (!o) return -1;
    o->type = BENCODE_STR;
    o->v.str.len = num;
    o->v.str.s = malloc(num);
    if (!o->v.str.s) { free(o); return -1; }
    memcpy(o->v.str.s, data + *pos, num);
    *pos += num;
    o->start = start;
    o->end = *pos;
    *out = o;
    return 0;
}

static int parse_list(const uint8_t *data, size_t len, size_t *pos, bencode **out, int depth) {
    size_t start = *pos;
    (*pos)++; // skip 'l'
    bencode *o = alloc_obj();
    if (!o) return -1;
    o->type = BENCODE_LIST;
    o->v.list.values = NULL;
    o->v.list.len = 0;
    while (*pos < len && data[*pos] != 'e') {
        if (depth > MAX_DEPTH) { bencode_free(o); return -1; }
        bencode *child = NULL;
        if (parse_internal(data, len, pos, &child, depth + 1) != 0) { bencode_free(o); return -1; }
        bencode **nv = realloc(o->v.list.values, sizeof(bencode *) * (o->v.list.len + 1));
        if (!nv) { bencode_free(child); bencode_free(o); return -1; }
        o->v.list.values = nv;
        o->v.list.values[o->v.list.len++] = child;
    }
    if (*pos >= len || data[*pos] != 'e') { bencode_free(o); return -1; }
    (*pos)++;
    o->start = start;
    o->end = *pos;
    *out = o;
    return 0;
}

static int parse_dict(const uint8_t *data, size_t len, size_t *pos, bencode **out, int depth) {
    size_t start = *pos;
    (*pos)++; // skip 'd'
    bencode *o = alloc_obj();
    if (!o) return -1;
    o->type = BENCODE_DICT;
    o->v.dict.keys = NULL;
    o->v.dict.values = NULL;
    o->v.dict.len = 0;
    while (*pos < len && data[*pos] != 'e') {
        bencode *keyobj = NULL;
        if (parse_str(data, len, pos, &keyobj) != 0) { bencode_free(o); return -1; }
        bencode *val = NULL;
        if (parse_internal(data, len, pos, &val, depth + 1) != 0) { bencode_free(keyobj); bencode_free(o); return -1; }
        char *k = malloc(keyobj->v.str.len + 1);
        if (!k) { bencode_free(keyobj); bencode_free(val); bencode_free(o); return -1; }
        memcpy(k, keyobj->v.str.s, keyobj->v.str.len);
        k[keyobj->v.str.len] = 0;
        bencode_free(keyobj);
        char **nk = realloc(o->v.dict.keys, sizeof(char *) * (o->v.dict.len + 1));
        bencode **nv = realloc(o->v.dict.values, sizeof(bencode *) * (o->v.dict.len + 1));
        if (!nk || !nv) { free(k); bencode_free(val); bencode_free(o); free(nk); free(nv); return -1; }
        o->v.dict.keys = nk;
        o->v.dict.values = nv;
        o->v.dict.keys[o->v.dict.len] = k;
        o->v.dict.values[o->v.dict.len] = val;
        o->v.dict.len++;
    }
    if (*pos >= len || data[*pos] != 'e') { bencode_free(o); return -1; }
    (*pos)++;
    o->start = start;
    o->end = *pos;
    *out = o;
    return 0;
}

static int parse_internal(const uint8_t *data, size_t len, size_t *pos, bencode **out, int depth) {
    if (*pos >= len) return -1;
    if (depth > MAX_DEPTH) return -1;
    switch (data[*pos]) {
    case 'i': return parse_int(data, len, pos, out);
    case 'l': return parse_list(data, len, pos, out, depth);
    case 'd': return parse_dict(data, len, pos, out, depth);
    default: return parse_str(data, len, pos, out);
    }
}

int bencode_parse(const uint8_t *data, size_t len, bencode **out) {
    size_t pos = 0;
    int r = parse_internal(data, len, &pos, out, 0);
    if (r != 0) return r;
    if (pos != len) {
        bencode_free(*out);
        return -1;
    }
    return 0;
}

void bencode_free(bencode *o) {
    if (!o) return;
    switch (o->type) {
    case BENCODE_INT:
        break;
    case BENCODE_STR:
        free(o->v.str.s);
        break;
    case BENCODE_LIST:
        for (size_t i = 0; i < o->v.list.len; ++i) bencode_free(o->v.list.values[i]);
        free(o->v.list.values);
        break;
    case BENCODE_DICT:
        for (size_t i = 0; i < o->v.dict.len; ++i) {
            free(o->v.dict.keys[i]);
            bencode_free(o->v.dict.values[i]);
        }
        free(o->v.dict.keys);
        free(o->v.dict.values);
        break;
    }
    free(o);
}

bencode *bencode_dict_get(bencode *dict, const char *key) {
    if (!dict || dict->type != BENCODE_DICT) return NULL;
    for (size_t i = 0; i < dict->v.dict.len; ++i) {
        if (strcmp(dict->v.dict.keys[i], key) == 0) return dict->v.dict.values[i];
    }
    return NULL;
}

struct encoder {
    uint8_t *buf;
    size_t len;
    size_t cap;
};

static int enc_put(struct encoder *e, const uint8_t *data, size_t n) {
    if (e->len + n > e->cap) {
        size_t nc = e->cap ? e->cap * 2 : 256;
        while (nc < e->len + n) nc *= 2;
        uint8_t *nb = realloc(e->buf, nc);
        if (!nb) return -1;
        e->buf = nb;
        e->cap = nc;
    }
    memcpy(e->buf + e->len, data, n);
    e->len += n;
    return 0;
}

static int enc_obj(struct encoder *e, const bencode *o) {
    char tmp[64];
    switch (o->type) {
    case BENCODE_INT: {
        int n = snprintf(tmp, sizeof(tmp), "i%lde", (long)o->v.i);
        return enc_put(e, (uint8_t *)tmp, (size_t)n);
    }
    case BENCODE_STR: {
        int n = snprintf(tmp, sizeof(tmp), "%zu:", o->v.str.len);
        if (enc_put(e, (uint8_t *)tmp, (size_t)n) != 0) return -1;
        return enc_put(e, o->v.str.s, o->v.str.len);
    }
    case BENCODE_LIST:
        if (enc_put(e, (uint8_t *)"l", 1) != 0) return -1;
        for (size_t i = 0; i < o->v.list.len; ++i) if (enc_obj(e, o->v.list.values[i]) != 0) return -1;
        return enc_put(e, (uint8_t *)"e", 1);
    case BENCODE_DICT:
        if (enc_put(e, (uint8_t *)"d", 1) != 0) return -1;
        for (size_t i = 0; i < o->v.dict.len; ++i) {
            size_t klen = strlen(o->v.dict.keys[i]);
            int n = snprintf(tmp, sizeof(tmp), "%zu:", klen);
            if (enc_put(e, (uint8_t *)tmp, (size_t)n) != 0) return -1;
            if (enc_put(e, (uint8_t *)o->v.dict.keys[i], klen) != 0) return -1;
            if (enc_obj(e, o->v.dict.values[i]) != 0) return -1;
        }
        return enc_put(e, (uint8_t *)"e", 1);
    }
    return -1;
}

int bencode_to_bytes(const bencode *obj, uint8_t **out, size_t *len) {
    struct encoder e = {0};
    if (enc_obj(&e, obj) != 0) { free(e.buf); return -1; }
    *out = e.buf;
    *len = e.len;
    return 0;
}

