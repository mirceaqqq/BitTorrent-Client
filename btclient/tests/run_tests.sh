#!/usr/bin/env bash
set -euo pipefail
CC=${CC:-gcc}
CFLAGS=${CFLAGS:--Wall -Wextra -Werror -O2 -g}
COMMON="../src/log.c ../src/util.c ../src/sha1.c ../src/bencode.c ../src/torrent.c ../src/storage.c ../src/net.c ../src/tracker_http.c ../src/peer.c ../src/piece_picker.c ../src/scheduler.c ../src/event_loop.c ../src/rate.c ../src/tui.c ../src/config.c"

build() {
  local src=$1 out=$2
  $CC $CFLAGS -I../src $src $COMMON -o $out
}

cd "$(dirname "$0")"

build test_sha1.c test_sha1
build test_bencode.c test_bencode
build test_piece_picker.c test_piece_picker
build test_torrent_parse.c test_torrent_parse

./test_sha1
./test_bencode
./test_piece_picker
./test_torrent_parse

echo "All tests passed"

