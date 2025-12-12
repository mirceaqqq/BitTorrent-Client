// Runtime configuration and CLI parsing.
#pragma once

#include <stdint.h>

typedef struct {
    char *torrent_path;
    char *save_dir;
    int max_conns;
    int listen_port;
    int seed_mode;
    int dht_enabled;
    int log_verbose;
} bt_config;

int config_parse(int argc, char **argv, bt_config *cfg);
void config_free(bt_config *cfg);
void config_usage(const char *prog);

