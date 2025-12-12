// Minimal TUI status line printed periodically.
#include "tui.h"
#include "util.h"

#include <stdio.h>

void tui_render(const torrent *tor, size_t completed_pieces, double down_rate, double up_rate,
                size_t peers, size_t unchoked, uint64_t start_ms) {
    (void)start_ms;
    double progress = (double)completed_pieces / (double)tor->piece_count * 100.0;
    uint64_t bytes_done = completed_pieces * (uint64_t)tor->piece_length;
    if (bytes_done > tor->total_length) bytes_done = tor->total_length;
    uint64_t remaining = tor->total_length - bytes_done;
    char dstr[32], ustr[32], eta[32];
    util_format_rate((uint64_t)down_rate, dstr, sizeof(dstr));
    util_format_rate((uint64_t)up_rate, ustr, sizeof(ustr));
    util_format_eta(remaining, down_rate, eta, sizeof(eta));
    printf("\r[%.1f%%] down %s up %s peers %zu (unchoked %zu) ETA %s      ", progress, dstr, ustr, peers, unchoked, eta);
    fflush(stdout);
}
