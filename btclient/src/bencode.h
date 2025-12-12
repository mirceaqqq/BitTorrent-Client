// Bencode parser/encoder for .torrent files and protocol payloads.
#pragma once

#include <stdint.h>
#include <stddef.h>

typedef enum {
    BENCODE_INT,
    BENCODE_STR,
    BENCODE_LIST,
    BENCODE_DICT,
} bencode_type;

typedef struct bencode {
    bencode_type type;
    size_t start;  // offset in original buffer
    size_t end;    // offset after element
    union {
        int64_t i;
        struct { uint8_t *s; size_t len; } str;
        struct { struct bencode **values; size_t len; } list;
        struct { char **keys; struct bencode **values; size_t len; } dict;
    } v;
} bencode;

int bencode_parse(const uint8_t *data, size_t len, bencode **out);
void bencode_free(bencode *obj);
bencode *bencode_dict_get(bencode *dict, const char *key);

int bencode_to_bytes(const bencode *obj, uint8_t **out, size_t *len);

