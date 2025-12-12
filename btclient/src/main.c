// CLI entrypoint that wires together tracker announces, peers, and the epoll loop.
#include "config.h"
#include "torrent.h"
#include "storage.h"
#include "piece_picker.h"
#include "tracker_http.h"
#include "net.h"
#include "peer.h"
#include "peer_wire.h"
#include "scheduler.h"
#include "tui.h"
#include "util.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/epoll.h>

static volatile sig_atomic_t stop_flag = 0;
static void on_sigint(int sig) { (void)sig; stop_flag = 1; }

typedef struct {
    bt_config cfg;
    torrent tor;
    storage st;
    piece_picker picker;
    event_loop *loop;
    scheduler sched;
    peer **peers;
    size_t peer_count;
    size_t peer_cap;
    tracker_peer *pool;
    size_t pool_len;
    size_t pool_idx;
    int listen_fd;
    char peer_id[20];
    uint64_t start_ms;
    uint64_t next_announce_ms;
    int seeding;
} client_ctx;

static void broadcast_have(size_t piece, void *u) {
    client_ctx *c = (client_ctx *)u;
    for (size_t i = 0; i < c->peer_count; ++i) {
        if (!peer_is_closed(c->peers[i])) peer_send_have(c->peers[i], piece);
    }
}

static void add_peer(client_ctx *c, peer *p) {
    if (c->peer_count == c->peer_cap) {
        size_t nc = c->peer_cap ? c->peer_cap * 2 : 32;
        peer **np = realloc(c->peers, nc * sizeof(peer *));
        if (!np) return;
        c->peers = np;
        c->peer_cap = nc;
    }
    c->peers[c->peer_count++] = p;
}

static void prune_peers(client_ctx *c) {
    for (size_t i = 0; i < c->peer_count; ) {
        if (peer_is_closed(c->peers[i])) {
            peer_free(c->peers[i]);
            c->peers[i] = c->peers[c->peer_count - 1];
            c->peer_count--;
        } else {
            ++i;
        }
    }
}

static int on_accept(int fd, uint32_t events, void *data) {
    client_ctx *c = (client_ctx *)data;
    if (!(events & EPOLLIN)) return 0;
    for (;;) {
        struct sockaddr_in addr;
        socklen_t alen = sizeof(addr);
        int nfd = accept(fd, (struct sockaddr *)&addr, &alen);
        if (nfd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            return -1;
        }
        net_set_nonblock(nfd);
        if ((int)c->peer_count >= c->cfg.max_conns) { close(nfd); continue; }
        peer *p = peer_create(c->loop, nfd, 0, &c->tor, &c->st, &c->picker, c->peer_id, broadcast_have, c);
        if (p) {
            add_peer(c, p);
            log_msg(LOG_INFO, "Incoming peer %s", inet_ntoa(addr.sin_addr));
        } else {
            close(nfd);
        }
    }
    return 0;
}

static void make_peer_id(char out[20]) {
    memset(out, 0, 20);
    memcpy(out, "-C0X00-", 7);
    util_random_bytes((uint8_t *)out + 7, 13);
    for (int i = 7; i < 20; ++i) {
        unsigned char c = out[i] % 36;
        out[i] = (c < 10) ? ('0' + c) : ('A' + c - 10);
    }
}

static uint64_t bytes_completed(const torrent *tor, size_t complete_pieces) {
    uint64_t bytes = (uint64_t)complete_pieces * tor->piece_length;
    if (complete_pieces == tor->piece_count) bytes = tor->total_length;
    if (bytes > tor->total_length) bytes = tor->total_length;
    return bytes;
}

static int do_announce(client_ctx *c, const char *event) {
    const char *url = c->tor.announce;
    if (!url && c->tor.announce_list_len > 0) url = c->tor.announce_list[0];
    if (!url) return -1;
    tracker_response res;
    uint64_t complete = bytes_completed(&c->tor, storage_completed_pieces(&c->st));
    uint64_t left = c->tor.total_length - complete;
    int r = tracker_http_announce(&c->tor, url, c->peer_id, c->cfg.listen_port, 0, complete, left, event, &res);
    if (r >= 0) {
        free(c->pool);
        c->pool = res.peers;
        c->pool_len = res.peer_count;
        c->pool_idx = 0;
        c->next_announce_ms = util_millis() + (res.interval > 0 ? (uint64_t)res.interval * 1000ull : 600000ull);
        log_msg(LOG_INFO, "Tracker returned %zu peers interval %d", res.peer_count, res.interval);
        res.peers = NULL; // ownership taken
    }
    tracker_response_free(&res);
    return r;
}

static void connect_from_pool(client_ctx *c) {
    while (c->peer_count < (size_t)c->cfg.max_conns && c->pool_idx < c->pool_len) {
        tracker_peer *tp = &c->pool[c->pool_idx++];
        char portbuf[8];
        snprintf(portbuf, sizeof(portbuf), "%u", tp->port);
        int fd = net_connect(tp->ip, portbuf);
        if (fd < 0) continue;
        peer *p = peer_create(c->loop, fd, 1, &c->tor, &c->st, &c->picker, c->peer_id, broadcast_have, c);
        if (p) {
            add_peer(c, p);
            log_msg(LOG_INFO, "Connected to %s:%s", tp->ip, portbuf);
        } else {
            close(fd);
        }
    }
}

int main(int argc, char **argv) {
    signal(SIGINT, on_sigint);
    client_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    if (config_parse(argc, argv, &ctx.cfg) != 0) return 1;
    if (ctx.cfg.log_verbose) log_set_level(LOG_DEBUG);

    if (torrent_load(ctx.cfg.torrent_path, &ctx.tor) != 0) return 1;
    if (storage_init(&ctx.st, &ctx.tor, ctx.cfg.save_dir) != 0) return 1;
    if (piece_picker_init(&ctx.picker, ctx.tor.piece_count, ctx.tor.total_length, ctx.tor.piece_length, BT_BLOCK_SIZE,
                          storage_bitfield(&ctx.st)) != 0) return 1;
    ctx.loop = event_loop_create();
    if (!ctx.loop) { log_msg(LOG_ERROR, "Failed to create event loop"); return 1; }
    ctx.listen_fd = net_listen(ctx.cfg.listen_port);
    if (ctx.listen_fd >= 0) {
        event_loop_add(ctx.loop, ctx.listen_fd, EPOLLIN, on_accept, &ctx);
        log_msg(LOG_INFO, "Listening on port %d", ctx.cfg.listen_port);
    }
    make_peer_id(ctx.peer_id);
    ctx.start_ms = util_millis();
    scheduler_init(&ctx.sched, ctx.start_ms, 4);

    do_announce(&ctx, "started");
    connect_from_pool(&ctx);

    while (!stop_flag) {
        event_loop_wait(ctx.loop, 200);
        prune_peers(&ctx);
        connect_from_pool(&ctx);

        uint64_t now = util_millis();
        for (size_t i = 0; i < ctx.peer_count; ++i) peer_tick(ctx.peers[i], now);
        scheduler_tick(&ctx.sched, ctx.peers, ctx.peer_count, now);

        size_t complete_pieces = storage_completed_pieces(&ctx.st);
        if (!ctx.seeding && complete_pieces == ctx.tor.piece_count) {
            log_msg(LOG_INFO, "Download complete, entering seeding mode");
            ctx.seeding = 1;
            if (!ctx.cfg.seed_mode) break;
        }
        if (ctx.next_announce_ms && now > ctx.next_announce_ms) do_announce(&ctx, NULL);

        double down_rate = 0, up_rate = 0;
        size_t unchoked = 0;
        for (size_t i = 0; i < ctx.peer_count; ++i) {
            if (peer_is_closed(ctx.peers[i])) continue;
            down_rate += peer_download_rate(ctx.peers[i]);
            up_rate += peer_upload_rate(ctx.peers[i]);
            if (!peer_is_choked(ctx.peers[i])) unchoked++;
        }
        tui_render(&ctx.tor, complete_pieces, down_rate, up_rate, ctx.peer_count, unchoked, ctx.start_ms);
    }

    do_announce(&ctx, "stopped");
    printf("\nExiting...\n");
    for (size_t i = 0; i < ctx.peer_count; ++i) {
        peer_close(ctx.peers[i]);
        peer_free(ctx.peers[i]);
    }
    free(ctx.peers);
    free(ctx.pool);
    if (ctx.listen_fd >= 0) close(ctx.listen_fd);
    event_loop_destroy(ctx.loop);
    storage_close(&ctx.st);
    torrent_free(&ctx.tor);
    config_free(&ctx.cfg);
    return 0;
}
