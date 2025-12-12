// CLI parsing for the BitTorrent client.
#include "config.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void config_usage(const char *prog) {
    fprintf(stderr, "Usage: %s <file.torrent> [--save-dir DIR] [--max-conns N] [--listen-port P] [--seed] [--dht off] [--verbose]\n", prog);
}

int config_parse(int argc, char **argv, bt_config *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->max_conns = 60;
    cfg->listen_port = 6881;
    cfg->seed_mode = 0;
    cfg->dht_enabled = 0;
    cfg->log_verbose = 0;

    if (argc < 2) {
        config_usage(argv[0]);
        return -1;
    }
    cfg->torrent_path = strdup(argv[1]);
    cfg->save_dir = strdup(".");

    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            free(cfg->save_dir);
            cfg->save_dir = strdup(argv[++i]);
        } else if (strcmp(argv[i], "--max-conns") == 0 && i + 1 < argc) {
            cfg->max_conns = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--listen-port") == 0 && i + 1 < argc) {
            cfg->listen_port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--seed") == 0) {
            cfg->seed_mode = 1;
        } else if (strcmp(argv[i], "--dht") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            cfg->dht_enabled = !(strcmp(v, "off") == 0 || strcmp(v, "0") == 0 || strcasecmp(v, "false") == 0);
        } else if (strcmp(argv[i], "--verbose") == 0) {
            cfg->log_verbose = 1;
        } else {
            log_msg(LOG_ERROR, "Unknown option: %s", argv[i]);
            config_usage(argv[0]);
            return -1;
        }
    }
    return 0;
}

void config_free(bt_config *cfg) {
    if (!cfg) return;
    free(cfg->torrent_path);
    free(cfg->save_dir);
}

