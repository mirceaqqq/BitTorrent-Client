// Epoll based dispatcher for socket readability/writability.
#pragma once

#include <stdint.h>

typedef struct event_loop event_loop;

typedef int (*event_cb)(int fd, uint32_t events, void *userdata);

event_loop *event_loop_create(void);
void event_loop_destroy(event_loop *loop);
int event_loop_add(event_loop *loop, int fd, uint32_t events, event_cb cb, void *data);
int event_loop_mod(event_loop *loop, int fd, uint32_t events, event_cb cb, void *data);
int event_loop_del(event_loop *loop, int fd);
int event_loop_wait(event_loop *loop, int timeout_ms);

