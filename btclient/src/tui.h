// Simple console progress updater.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "torrent.h"
#include "rate.h"

void tui_render(const torrent *tor, size_t completed_pieces, double down_rate, double up_rate,
                size_t peers, size_t unchoked, uint64_t start_ms);
