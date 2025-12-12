// Networking helpers with non-blocking sockets.
#include "net.h"
#include "log.h"

#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>

int net_set_nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int net_listen(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    if (listen(fd, 128) != 0) { close(fd); return -1; }
    net_set_nonblock(fd);
    return fd;
}

int net_connect(const char *host, const char *port) {
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_INET;
    int err = getaddrinfo(host, port, &hints, &res);
    if (err != 0) { log_msg(LOG_ERROR, "getaddrinfo %s:%s: %s", host, port, gai_strerror(err)); return -1; }
    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        net_set_nonblock(fd);
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) != 0) {
            if (errno != EINPROGRESS) { close(fd); fd = -1; continue; }
        }
        break;
    }
    freeaddrinfo(res);
    return fd;
}

ssize_t net_read(int fd, void *buf, size_t len) {
    for (;;) {
        ssize_t r = read(fd, buf, len);
        if (r < 0 && (errno == EINTR)) continue;
        return r;
    }
}

ssize_t net_write(int fd, const void *buf, size_t len) {
    for (;;) {
        ssize_t r = write(fd, buf, len);
        if (r < 0 && errno == EINTR) continue;
        return r;
    }
}

