// HTTP tracker announce client.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "torrent.h"

typedef struct {
    char ip[64];
    uint16_t port;
} tracker_peer;

typedef struct {
    tracker_peer *peers;
    size_t peer_count;
    int interval;
} tracker_response;

int tracker_http_announce(const torrent *tor, const char *url, const char peer_id[20], uint16_t port,
                          uint64_t uploaded, uint64_t downloaded, uint64_t left, const char *event,
                          tracker_response *out);
void tracker_response_free(tracker_response *r);

