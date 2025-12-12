// Socket helpers for non-blocking TCP.
#pragma once

#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>

int net_set_nonblock(int fd);
int net_listen(int port);
int net_connect(const char *host, const char *port); // returns non-blocking fd or -1

ssize_t net_read(int fd, void *buf, size_t len);
ssize_t net_write(int fd, const void *buf, size_t len);

