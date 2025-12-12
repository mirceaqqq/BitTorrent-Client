// Handles the BitTorrent peer wire protocol, keepalives, and piece exchange.
#include "peer.h"
#include "peer_wire.h"
#include "log.h"
#include "net.h"
#include "util.h"
#include "sha1.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/epoll.h>

#define MAX_PIPELINE 8
#define KEEPALIVE_MS 90000

static void queue(peer *p, const void *data, size_t len) {
    if (p->closed) return;
    if (p->out_len + len > p->out_cap) {
        size_t nc = p->out_cap ? p->out_cap * 2 : 2048;
        while (nc < p->out_len + len) nc *= 2;
        uint8_t *nb = realloc(p->outbuf, nc);
        if (!nb) return;
        p->outbuf = nb;
        p->out_cap = nc;
    }
    memcpy(p->outbuf + p->out_len, data, len);
    p->out_len += len;
}

static void send_handshake(peer *p) {
    uint8_t hs[1 + BT_PSTRLEN + BT_RESERVED_LEN + 20 + 20];
    hs[0] = BT_PSTRLEN;
    memcpy(hs + 1, BT_PSTR, BT_PSTRLEN);
    memset(hs + 1 + BT_PSTRLEN, 0, BT_RESERVED_LEN);
    memcpy(hs + 1 + BT_PSTRLEN + BT_RESERVED_LEN, p->tor->info_hash, 20);
    memcpy(hs + 1 + BT_PSTRLEN + BT_RESERVED_LEN + 20, p->my_peer_id, 20);
    queue(p, hs, sizeof(hs));
    p->handshake_sent = 1;
}

static void send_message(peer *p, uint8_t id, const uint8_t *payload, size_t payload_len) {
    uint32_t len = htonl((uint32_t)(payload_len + 1));
    queue(p, &len, 4);
    queue(p, &id, 1);
    if (payload_len) queue(p, payload, payload_len);
}

static void send_keepalive(peer *p) {
    uint32_t zero = 0;
    queue(p, &zero, 4);
}

static void send_interested(peer *p) { send_message(p, BT_MSG_INTERESTED, NULL, 0); p->am_interested = 1; }
void peer_set_choke(peer *p, int choke) {
    if (choke == p->am_choking) return;
    p->am_choking = choke;
    send_message(p, choke ? BT_MSG_CHOKE : BT_MSG_UNCHOKE, NULL, 0);
}

int peer_send_have(peer *p, size_t piece) {
    uint32_t idx = htonl((uint32_t)piece);
    send_message(p, BT_MSG_HAVE, (uint8_t *)&idx, 4);
    return 0;
}

static void send_request(peer *p, size_t piece, size_t offset, size_t len) {
    uint8_t buf[12];
    uint32_t v;
    v = htonl((uint32_t)piece); memcpy(buf, &v, 4);
    v = htonl((uint32_t)offset); memcpy(buf + 4, &v, 4);
    v = htonl((uint32_t)len); memcpy(buf + 8, &v, 4);
    send_message(p, BT_MSG_REQUEST, buf, sizeof(buf));
    p->inflight++;
    piece_picker_mark_requested(p->picker, piece, offset);
}

static void send_piece(peer *p, size_t piece, size_t offset, const uint8_t *data, size_t len) {
    uint32_t msg_len = htonl((uint32_t)(len + 9));
    uint8_t header[9];
    header[0] = BT_MSG_PIECE;
    uint32_t v = htonl((uint32_t)piece); memcpy(header + 1, &v, 4);
    v = htonl((uint32_t)offset); memcpy(header + 5, &v, 4);
    queue(p, &msg_len, 4);
    queue(p, header, sizeof(header));
    queue(p, data, len);
}

static void handle_have(peer *p, uint32_t piece) {
    piece_picker_add_have(p->picker, piece);
    if (!piece_picker_is_complete(p->picker, piece) && !p->am_interested) send_interested(p);
}

static int ensure_peer_bitfield(peer *p) {
    if (p->bitfield) return 0;
    size_t bytes = (p->piece_count + 7) / 8;
    p->bitfield = calloc(bytes, 1);
    p->bitfield_len = bytes;
    return p->bitfield ? 0 : -1;
}

static int verify_piece(peer *p, size_t piece) {
    uint64_t start = (uint64_t)piece * p->tor->piece_length;
    uint64_t remain = p->tor->total_length - start;
    size_t len = remain < (uint64_t)p->tor->piece_length ? (size_t)remain : (size_t)p->tor->piece_length;
    uint8_t *buf = malloc(len);
    if (!buf) return -1;
    if (storage_read_block(p->st, piece, 0, buf, len) != 0) { free(buf); return -1; }
    uint8_t hash[20];
    sha1_bytes(buf, len, hash);
    free(buf);
    if (memcmp(hash, p->tor->pieces + piece * 20, 20) == 0) {
        piece_picker_mark_complete(p->picker, piece);
        storage_mark_complete(p->st, piece);
        if (p->on_piece_verified) p->on_piece_verified(piece, p->cb_user);
        return 0;
    }
    piece_picker_reset_piece(p->picker, piece);
    return -1;
}

static void maybe_set_interested(peer *p) {
    for (size_t i = 0; i < p->piece_count; ++i) {
        if (!bitfield_get(p->picker->complete, i) && p->bitfield && bitfield_get(p->bitfield, i)) {
            if (!p->am_interested) send_interested(p);
            return;
        }
    }
}

static void request_more(peer *p) {
    if (p->peer_choking) return;
    uint64_t now = util_millis();
    p->last_active_ms = now;
    while (p->inflight < MAX_PIPELINE) {
        size_t piece, off, len;
        int endgame = piece_picker_remaining(p->picker) < 5;
        if (piece_picker_next(p->picker, &piece, &off, &len, endgame) != 0) break;
        send_request(p, piece, off, len);
    }
}

static int handle_piece(peer *p, uint32_t piece, uint32_t begin, const uint8_t *blk, size_t len) {
    if (storage_write_block(p->st, piece, begin, blk, len) != 0) return -1;
    rate_add(&p->down_rate, util_millis(), len);
    if (p->inflight > 0) p->inflight--;
    int done = piece_picker_block_done(p->picker, piece, begin);
    if (done) {
        if (verify_piece(p, piece) == 0) {
            log_msg(LOG_INFO, "Verified piece %u", piece);
        } else {
            log_msg(LOG_WARN, "Piece %u failed hash, retrying", piece);
        }
    }
    request_more(p);
    return 0;
}

static int handle_request(peer *p, uint32_t piece, uint32_t begin, uint32_t length) {
    if (p->am_choking) return 0;
    if (!piece_picker_is_complete(p->picker, piece)) return 0;
    uint8_t *buf = malloc(length);
    if (!buf) return -1;
    if (storage_read_block(p->st, piece, begin, buf, length) != 0) { free(buf); return -1; }
    send_piece(p, piece, begin, buf, length);
    rate_add(&p->up_rate, util_millis(), length);
    free(buf);
    return 0;
}

static int process_messages(peer *p) {
    size_t pos = 0;
    while (p->in_len - pos >= 4) {
        uint32_t len;
        memcpy(&len, p->inbuf + pos, 4);
        len = ntohl(len);
        if (len == 0) { pos += 4; continue; }
        if (p->in_len - pos < 4 + len) break;
        uint8_t id = p->inbuf[pos + 4];
        const uint8_t *payload = p->inbuf + pos + 5;
        size_t paylen = len - 1;
        switch (id) {
        case BT_MSG_CHOKE: p->peer_choking = 1; break;
        case BT_MSG_UNCHOKE: p->peer_choking = 0; request_more(p); break;
        case BT_MSG_INTERESTED: p->peer_interested = 1; break;
        case BT_MSG_NOT_INTERESTED: p->peer_interested = 0; break;
        case BT_MSG_HAVE:
            if (paylen >= 4) {
                uint32_t piece; memcpy(&piece, payload, 4); piece = ntohl(piece);
                handle_have(p, piece);
                if (p->bitfield) bitfield_set(p->bitfield, piece);
            }
            break;
        case BT_MSG_BITFIELD:
            ensure_peer_bitfield(p);
            memcpy(p->bitfield, payload, paylen > p->bitfield_len ? p->bitfield_len : paylen);
            piece_picker_add_bitfield(p->picker, p->bitfield, p->piece_count);
            maybe_set_interested(p);
            break;
        case BT_MSG_REQUEST:
            if (paylen >= 12) {
                uint32_t piece, begin, length;
                memcpy(&piece, payload, 4); piece = ntohl(piece);
                memcpy(&begin, payload + 4, 4); begin = ntohl(begin);
                memcpy(&length, payload + 8, 4); length = ntohl(length);
                handle_request(p, piece, begin, length);
            }
            break;
        case BT_MSG_PIECE:
            if (paylen >= 8) {
                uint32_t piece, begin;
                memcpy(&piece, payload, 4); piece = ntohl(piece);
                memcpy(&begin, payload + 4, 4); begin = ntohl(begin);
                size_t blen = paylen - 8;
                handle_piece(p, piece, begin, payload + 8, blen);
            }
            break;
        default:
            break;
        }
        pos += 4 + len;
    }
    if (pos > 0) {
        memmove(p->inbuf, p->inbuf + pos, p->in_len - pos);
        p->in_len -= pos;
    }
    return 0;
}

static int handle_handshake(peer *p) {
    const size_t HS_LEN = 49 + BT_PSTRLEN;
    if (p->in_len < HS_LEN) return 0;
    if (p->inbuf[0] != BT_PSTRLEN || memcmp(p->inbuf + 1, BT_PSTR, BT_PSTRLEN) != 0) return -1;
    const uint8_t *info = p->inbuf + 1 + BT_PSTRLEN + BT_RESERVED_LEN;
    if (memcmp(info, p->tor->info_hash, 20) != 0) return -1;
    memcpy(p->peer_id, info + 20, 20);
    memmove(p->inbuf, p->inbuf + HS_LEN, p->in_len - HS_LEN);
    p->in_len -= HS_LEN;
    p->handshake_done = 1;
    size_t bytes = (p->piece_count + 7) / 8;
    uint8_t *bf = malloc(bytes);
    memcpy(bf, p->picker->complete, bytes);
    uint32_t len = htonl((uint32_t)(bytes + 1));
    uint8_t id = BT_MSG_BITFIELD;
    queue(p, &len, 4);
    queue(p, &id, 1);
    queue(p, bf, bytes);
    free(bf);
    maybe_set_interested(p);
    return 0;
}

static int handle_read(peer *p) {
    for (;;) {
        ssize_t r = net_read(p->fd, p->inbuf + p->in_len, sizeof(p->inbuf) - p->in_len);
        if (r < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            return -1;
        } else if (r == 0) {
            return -1;
        } else {
            p->in_len += (size_t)r;
            p->last_active_ms = util_millis();
            if (!p->handshake_done) {
                if (handle_handshake(p) != 0) return -1;
            }
            if (p->handshake_done) process_messages(p);
        }
    }
    return 0;
}

static int handle_write(peer *p) {
    if (!p->connected && p->outgoing) {
        int err = 0; socklen_t len = sizeof(err);
        if (getsockopt(p->fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) return -1;
        p->connected = 1;
        send_handshake(p);
    } else if (!p->handshake_sent && !p->outgoing) {
        send_handshake(p);
    }
    while (p->out_len > 0) {
        ssize_t w = net_write(p->fd, p->outbuf, p->out_len);
        if (w < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            return -1;
        }
        p->last_active_ms = util_millis();
        if (w > 0) {
            memmove(p->outbuf, p->outbuf + w, p->out_len - w);
            p->out_len -= (size_t)w;
        }
    }
    return 0;
}

int peer_on_event(int fd, uint32_t events, void *data) {
    (void)fd;
    peer *p = (peer *)data;
    if (p->closed) return -1;
    if (events & (EPOLLHUP | EPOLLERR)) { peer_close(p); return -1; }
    if (events & EPOLLOUT) {
        if (handle_write(p) != 0) { peer_close(p); return -1; }
    }
    if (events & EPOLLIN) {
        if (handle_read(p) != 0) { peer_close(p); return -1; }
    }
    return 0;
}

peer *peer_create(event_loop *loop, int fd, int outgoing, const torrent *tor, storage *st,
                  piece_picker *picker, const char my_peer_id[20],
                  void (*on_piece_verified)(size_t, void *), void *cb_user) {
    peer *p = calloc(1, sizeof(peer));
    if (!p) return NULL;
    p->fd = fd;
    p->outgoing = outgoing;
    p->tor = tor;
    p->st = st;
    p->picker = picker;
    p->loop = loop;
    memcpy(p->my_peer_id, my_peer_id, 20);
    p->piece_count = tor->piece_count;
    p->peer_choking = 1;
    p->am_choking = 1;
    p->handshake_sent = 0;
    p->on_piece_verified = on_piece_verified;
    p->cb_user = cb_user;
    rate_init(&p->down_rate, util_millis());
    rate_init(&p->up_rate, util_millis());
    event_loop_add(loop, fd, EPOLLIN | EPOLLOUT, peer_on_event, p);
    return p;
}

void peer_tick(peer *p, uint64_t now_ms) {
    if (p->closed) return;
    if (!p->handshake_sent && !p->outgoing) send_handshake(p);
    if (now_ms - p->last_keepalive_ms > KEEPALIVE_MS) {
        send_keepalive(p);
        p->last_keepalive_ms = now_ms;
    }
    request_more(p);
}

int peer_is_connected(const peer *p) { return !p->closed && p->handshake_done; }
int peer_is_interested(const peer *p) { return p->peer_interested; }
int peer_is_choked(const peer *p) { return p->am_choking; }
double peer_download_rate(const peer *p) { return rate_get(&p->down_rate, util_millis()); }
double peer_upload_rate(const peer *p) { return rate_get(&p->up_rate, util_millis()); }

void peer_close(peer *p) {
    if (!p || p->closed) return;
    event_loop_del(p->loop, p->fd);
    close(p->fd);
    p->closed = 1;
}

void peer_free(peer *p) {
    if (!p) return;
    free(p->bitfield);
    free(p->outbuf);
    free(p);
}

int peer_is_closed(const peer *p) { return p->closed; }
