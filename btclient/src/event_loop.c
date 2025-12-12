// Thin wrapper around epoll with callback dispatch.
#include "event_loop.h"
#include "log.h"

#include <stdlib.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>

struct watcher {
    int fd;
    uint32_t events;
    event_cb cb;
    void *data;
};

struct event_loop {
    int epfd;
    struct watcher *watchers;
    size_t count;
};

event_loop *event_loop_create(void) {
    event_loop *l = calloc(1, sizeof(event_loop));
    if (!l) return NULL;
    l->epfd = epoll_create1(0);
    if (l->epfd < 0) { free(l); return NULL; }
    return l;
}

static struct watcher *find_watcher(event_loop *l, int fd) {
    for (size_t i = 0; i < l->count; ++i) if (l->watchers[i].fd == fd) return &l->watchers[i];
    return NULL;
}

int event_loop_add(event_loop *l, int fd, uint32_t events, event_cb cb, void *data) {
    struct epoll_event ev = { .events = events | EPOLLET, .data.fd = fd };
    if (epoll_ctl(l->epfd, EPOLL_CTL_ADD, fd, &ev) != 0) {
        log_msg(LOG_ERROR, "epoll add fd %d: %s", fd, strerror(errno));
        return -1;
    }
    struct watcher *w = realloc(l->watchers, sizeof(*w) * (l->count + 1));
    if (!w) return -1;
    l->watchers = w;
    l->watchers[l->count].fd = fd;
    l->watchers[l->count].events = ev.events;
    l->watchers[l->count].cb = cb;
    l->watchers[l->count].data = data;
    l->count++;
    return 0;
}

int event_loop_mod(event_loop *l, int fd, uint32_t events, event_cb cb, void *data) {
    struct epoll_event ev = { .events = events | EPOLLET, .data.fd = fd };
    if (epoll_ctl(l->epfd, EPOLL_CTL_MOD, fd, &ev) != 0) {
        log_msg(LOG_ERROR, "epoll mod fd %d: %s", fd, strerror(errno));
        return -1;
    }
    struct watcher *w = find_watcher(l, fd);
    if (w) {
        w->events = ev.events;
        w->cb = cb;
        w->data = data;
    }
    return 0;
}

int event_loop_del(event_loop *l, int fd) {
    epoll_ctl(l->epfd, EPOLL_CTL_DEL, fd, NULL);
    for (size_t i = 0; i < l->count; ++i) {
        if (l->watchers[i].fd == fd) {
            l->watchers[i] = l->watchers[l->count - 1];
            l->count--;
            break;
        }
    }
    return 0;
}

int event_loop_wait(event_loop *l, int timeout_ms) {
    struct epoll_event events[64];
    int n = epoll_wait(l->epfd, events, 64, timeout_ms);
    if (n < 0) {
        if (errno == EINTR) return 0;
        log_msg(LOG_ERROR, "epoll_wait: %s", strerror(errno));
        return -1;
    }
    for (int i = 0; i < n; ++i) {
        struct watcher *w = find_watcher(l, events[i].data.fd);
        if (w && w->cb) {
            if (w->cb(w->fd, events[i].events, w->data) < 0) {
                // callback closed fd; ignore
            }
        }
    }
    return n;
}

void event_loop_destroy(event_loop *l) {
    if (!l) return;
    close(l->epfd);
    free(l->watchers);
    free(l);
}

