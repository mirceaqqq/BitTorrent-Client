// Peer connection state machine and message handling.
#pragma once

#include <stdint.h>
#include <stddef.h>

#include "torrent.h"
#include "storage.h"
#include "piece_picker.h"
#include "event_loop.h"
#include "rate.h"

typedef struct peer {
    int fd;
    int closed;
    int handshake_done;
    int outgoing;
    int connected;
    int handshake_sent;
    int peer_choking;
    int am_choking;
    int peer_interested;
    int am_interested;
    uint8_t peer_id[20];

    uint8_t *bitfield;
    size_t bitfield_len;
    size_t piece_count;

    const torrent *tor;
    storage *st;
    piece_picker *picker;
    event_loop *loop;
    char my_peer_id[20];
    void (*on_piece_verified)(size_t piece, void *user);
    void *cb_user;

    uint8_t inbuf[65536];
    size_t in_len;
    uint8_t *outbuf;
    size_t out_len;
    size_t out_cap;

    int inflight;
    rate_counter down_rate;
    rate_counter up_rate;

    uint64_t last_active_ms;
    uint64_t last_keepalive_ms;
} peer;

peer *peer_create(event_loop *loop, int fd, int outgoing, const torrent *tor, storage *st,
                  piece_picker *picker, const char my_peer_id[20],
                  void (*on_piece_verified)(size_t, void *), void *cb_user);
void peer_close(peer *p);
void peer_free(peer *p);

int peer_on_event(int fd, uint32_t events, void *data);
void peer_tick(peer *p, uint64_t now_ms);

int peer_is_connected(const peer *p);
int peer_is_interested(const peer *p);
int peer_is_choked(const peer *p);
int peer_is_closed(const peer *p);
double peer_download_rate(const peer *p);
double peer_upload_rate(const peer *p);
void peer_set_choke(peer *p, int choke);
int peer_send_have(peer *p, size_t piece);
