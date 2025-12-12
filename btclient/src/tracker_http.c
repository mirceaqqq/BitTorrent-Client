// Minimal HTTP tracker announce (blocking).
#include "tracker_http.h"
#include "bencode.h"
#include "net.h"
#include "log.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <netdb.h>

static void url_encode(const uint8_t *in, size_t len, char *out, size_t outlen) {
    static const char hex[] = "0123456789ABCDEF";
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 3 < outlen; ++i) {
        unsigned char c = in[i];
        if (('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z') || ('0' <= c && c <= '9') || c == '.' || c == '-' || c == '_') {
            out[pos++] = c;
        } else {
            out[pos++] = '%';
            out[pos++] = hex[c >> 4];
            out[pos++] = hex[c & 0xF];
        }
    }
    out[pos] = 0;
}

static int parse_url(const char *url, char **host, char **port, char **path) {
    const char *p = strstr(url, "://");
    const char *cur = url;
    if (p) cur = p + 3;
    const char *slash = strchr(cur, '/');
    const char *colon = strchr(cur, ':');
    if (!slash) slash = url + strlen(url);
    if (colon && colon < slash) {
        *host = strndup(cur, colon - cur);
        *port = strndup(colon + 1, slash - colon - 1);
    } else {
        *host = strndup(cur, slash - cur);
        *port = strdup("80");
    }
    *path = strdup(slash);
    return (*host && *port && *path) ? 0 : -1;
}

static int connect_blocking(const char *host, const char *port) {
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_INET;
    int err = getaddrinfo(host, port, &hints, &res);
    if (err != 0) { log_msg(LOG_ERROR, "tracker getaddrinfo: %s", gai_strerror(err)); return -1; }
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        struct timeval tv = { .tv_sec = 10, .tv_usec = 0 };
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd); fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

static int parse_peers_compact(const uint8_t *buf, size_t len, tracker_response *out) {
    if (len % 6 != 0) return -1;
    size_t count = len / 6;
    out->peers = calloc(count, sizeof(tracker_peer));
    if (!out->peers) return -1;
    out->peer_count = count;
    for (size_t i = 0; i < count; ++i) {
        uint8_t ip[4];
        memcpy(ip, buf + i * 6, 4);
        snprintf(out->peers[i].ip, sizeof(out->peers[i].ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        out->peers[i].port = ((uint16_t)buf[i * 6 + 4] << 8) | buf[i * 6 + 5];
    }
    return 0;
}

static int parse_peers_list(bencode *lst, tracker_response *out) {
    out->peers = calloc(lst->v.list.len, sizeof(tracker_peer));
    if (!out->peers) return -1;
    out->peer_count = 0;
    for (size_t i = 0; i < lst->v.list.len; ++i) {
        bencode *d = lst->v.list.values[i];
        if (d->type != BENCODE_DICT) continue;
        bencode *ip = bencode_dict_get(d, "ip");
        bencode *port = bencode_dict_get(d, "port");
        if (ip && ip->type == BENCODE_STR && port && port->type == BENCODE_INT) {
            tracker_peer *p = &out->peers[out->peer_count++];
            size_t len = ip->v.str.len < sizeof(p->ip) - 1 ? ip->v.str.len : sizeof(p->ip) - 1;
            memcpy(p->ip, ip->v.str.s, len);
            p->ip[len] = 0;
            p->port = (uint16_t)port->v.i;
        }
    }
    return 0;
}

int tracker_http_announce(const torrent *tor, const char *url, const char peer_id[20], uint16_t port,
                          uint64_t uploaded, uint64_t downloaded, uint64_t left, const char *event,
                          tracker_response *out) {
    memset(out, 0, sizeof(*out));
    char *host = NULL, *rport = NULL, *path = NULL;
    if (parse_url(url, &host, &rport, &path) != 0) return -1;

    char ih[128], pid[128];
    url_encode(tor->info_hash, 20, ih, sizeof(ih));
    url_encode((const uint8_t *)peer_id, 20, pid, sizeof(pid));

    char query[1024];
    snprintf(query, sizeof(query),
             "%s?info_hash=%s&peer_id=%s&port=%u&uploaded=%llu&downloaded=%llu&left=%llu&compact=1%s%s",
             path, ih, pid, (unsigned)port,
             (unsigned long long)uploaded, (unsigned long long)downloaded, (unsigned long long)left,
             event ? "&event=" : "", event ? event : "");

    int fd = connect_blocking(host, rport);
    if (fd < 0) { free(host); free(rport); free(path); return -1; }

    char req[2048];
    snprintf(req, sizeof(req),
             "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: cbtclient/0.1\r\nConnection: close\r\n\r\n",
             query, host);
    if (net_write(fd, req, strlen(req)) < 0) { close(fd); free(host); free(rport); free(path); return -1; }

    size_t cap = 8192, len = 0;
    uint8_t *buf = malloc(cap);
    if (!buf) { close(fd); free(host); free(rport); free(path); return -1; }
    for (;;) {
        if (len == cap) { cap *= 2; buf = realloc(buf, cap); }
        ssize_t r = net_read(fd, buf + len, cap - len);
        if (r <= 0) break;
        len += (size_t)r;
    }
    close(fd);
    free(host); free(rport); free(path);

    char *body = strstr((char *)buf, "\r\n\r\n");
    if (!body) { free(buf); return -1; }
    body += 4;
    size_t body_len = len - (body - (char *)buf);

    bencode *resp = NULL;
    if (bencode_parse((uint8_t *)body, body_len, &resp) != 0) { free(buf); return -1; }
    if (resp->type != BENCODE_DICT) { bencode_free(resp); free(buf); return -1; }
    bencode *failure = bencode_dict_get(resp, "failure reason");
    if (failure) {
        log_msg(LOG_WARN, "Tracker failure: %.*s", (int)failure->v.str.len, (char *)failure->v.str.s);
        bencode_free(resp); free(buf); return -1;
    }
    bencode *interval = bencode_dict_get(resp, "interval");
    if (interval && interval->type == BENCODE_INT) out->interval = (int)interval->v.i;
    bencode *peers = bencode_dict_get(resp, "peers");
    if (peers && peers->type == BENCODE_STR) {
        parse_peers_compact(peers->v.str.s, peers->v.str.len, out);
    } else if (peers && peers->type == BENCODE_LIST) {
        parse_peers_list(peers, out);
    }
    bencode_free(resp);
    free(buf);
    return (int)out->peer_count;
}

void tracker_response_free(tracker_response *r) {
    if (!r) return;
    free(r->peers);
    r->peers = NULL;
    r->peer_count = 0;
}

