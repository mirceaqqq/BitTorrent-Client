#include "../src/bencode.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int roundtrip(const char *src) {
    bencode *obj = NULL;
    if (bencode_parse((const uint8_t *)src, strlen(src), &obj) != 0) {
        fprintf(stderr, "parse failed for %s\n", src);
        return 1;
    }
    uint8_t *out = NULL; size_t len = 0;
    if (bencode_to_bytes(obj, &out, &len) != 0) { bencode_free(obj); return 1; }
    int rc = (len != strlen(src) || memcmp(out, src, len) != 0);
    if (rc) fprintf(stderr, "roundtrip mismatch for %s\n", src);
    free(out);
    bencode_free(obj);
    return rc;
}

int main(void) {
    int fail = 0;
    fail += roundtrip("i42e");
    fail += roundtrip("4:spam");
    fail += roundtrip("l4:spami3ee");
    fail += roundtrip("d3:foo3:bar4:listli1ei2eee");
    if (!fail) printf("bencode tests passed\\n");
    return fail;
}

