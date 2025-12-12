#include "../src/sha1.h"
#include <stdio.h>
#include <string.h>

static int check(const char *msg, const char *expected_hex) {
    uint8_t out[20];
    sha1_bytes((const uint8_t *)msg, strlen(msg), out);
    char hex[41];
    for (int i = 0; i < 20; ++i) sprintf(hex + i * 2, "%02x", out[i]);
    if (strcmp(hex, expected_hex) != 0) {
        fprintf(stderr, "sha1(%s) = %s expected %s\n", msg, hex, expected_hex);
        return 1;
    }
    return 0;
}

int main(void) {
    int fails = 0;
    fails += check("", "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    fails += check("abc", "a9993e364706816aba3e25717850c26c9cd0d89d");
    fails += check("The quick brown fox jumps over the lazy dog", "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
    if (fails == 0) printf("sha1 tests passed\\n");
    return fails;
}

