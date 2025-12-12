#include "../src/torrent.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    torrent t;
    if (torrent_load("data/sample.torrent", &t) != 0) {
        fprintf(stderr, "failed to load torrent\n");
        return 1;
    }
    const char *expected = "dd169ff27301ad62d9c04676c0ff5313f5ca5dd0";
    char hex[41];
    for (int i = 0; i < 20; ++i) sprintf(hex + i * 2, "%02x", t.info_hash[i]);
    if (strcmp(hex, expected) != 0) {
        fprintf(stderr, "info hash mismatch %s != %s\n", hex, expected);
        torrent_free(&t);
        return 1;
    }
    if (t.piece_count != 1 || t.total_length != 17) {
        fprintf(stderr, "metadata mismatch\n");
        torrent_free(&t);
        return 1;
    }
    torrent_free(&t);
    printf("torrent parse test passed\n");
    return 0;
}
