// BitTorrent wire protocol constants and helpers.
#pragma once

#include <stdint.h>

#define BT_PSTR "BitTorrent protocol"
#define BT_PSTRLEN 19
#define BT_RESERVED_LEN 8
#define BT_BLOCK_SIZE 16384

enum {
    BT_MSG_CHOKE = 0,
    BT_MSG_UNCHOKE = 1,
    BT_MSG_INTERESTED = 2,
    BT_MSG_NOT_INTERESTED = 3,
    BT_MSG_HAVE = 4,
    BT_MSG_BITFIELD = 5,
    BT_MSG_REQUEST = 6,
    BT_MSG_PIECE = 7,
    BT_MSG_CANCEL = 8,
};

