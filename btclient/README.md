# BitTorrent Client in Pure C

A minimal-yet-complete BitTorrent client written from scratch in C11 using only libc/POSIX calls. It parses `.torrent` files, talks to HTTP trackers, speaks the peer wire protocol over non-blocking sockets (epoll), verifies pieces with a hand-rolled SHA-1, persists progress to disk, and resumes after restarts.

## Build

```
mkdir -p build && cd build
cmake .. && make -j
# or
cd btclient && make -j
```

Build flags default to `-Wall -Wextra -Werror -O2 -g`. Disable sanitizers by editing `CMakeLists.txt`/`Makefile` if needed.

## Run

```
./btclient <path/to/file.torrent> [--save-dir DIR] [--max-conns N] [--listen-port 6881] [--seed] [--dht off] [--verbose]
```

Examples:

- Download into `out/` with up to 40 peers on port 7000:
  `./btclient ubuntu.torrent --save-dir out --max-conns 40 --listen-port 7000`
- Continue seeding after completion:
  `./btclient ubuntu.torrent --seed`

A short status line is printed periodically: progress, up/down rates, peer counts, and ETA. Ctrl+C will flush the resume state and exit gracefully.

## Architecture (src/)

- `main.c` – CLI bootstrap, tracker announces, peer dialing/accept, epoll loop, seeding switch.
- `config.*` – CLI option parsing.
- `log.*` – leveled logger with timestamps.
- `util.*` – time helpers, human-readable sizes/eta, randomness, bitfields.
- `sha1.*` – pure C SHA-1 used for piece verification and info-hash.
- `bencode.*` – bencode parser/encoder with bounds checks.
- `torrent.*` – .torrent loader, info-hash computation, metadata flattening.
- `storage.*` – disk layout for single/multi-file, preallocation, block I/O, fast-resume bitfield (`.state`).
- `tracker_http.*` – HTTP announce client (compact peers parsing, interval handling).
- `net.*` – non-blocking socket helpers.
- `event_loop.*` – epoll ET dispatcher.
- `peer_wire.h` – protocol constants and message IDs.
- `piece_picker.*` – rarest-first selection, block tracking, endgame re-requests.
- `peer.*` – handshake, message framing, keepalives, request/response, integrity checks.
- `scheduler.*` – choke/unchoke with optimistic slot.
- `rate.*` – sliding-window rate estimation.
- `tui.*` – console status rendering.

## Tests

Unit tests cover SHA-1 vectors, bencode round-trips, piece picker invariants, and parsing the bundled sample torrent. Run them with:

```
cd btclient/tests
./run_tests.sh
```

## Sample Data

`tests/data/sample.torrent` plus `sample.txt` is a tiny single-file torrent (announce points to localhost) used for parser tests and as a mock payload. Its info-hash is `dd169ff27301ad62d9c04676c0ff5313f5ca5dd0`.

## Notes & Limitations

- HTTP trackers only; no DHT/PEX/uTP/encryption.
- IPv4 peers; IPv6 optional but not validated.
- Non-goals: magnet links, selective download, advanced disk scheduling.
- Ensure you only download or seed content you have rights to distribute.

## Live Download

Grab a small, legal torrent (e.g., a Linux netinst image) and run `./btclient file.torrent --save-dir out`. Watch the log for tracker announces, peer handshakes, piece verification, and the status line reaching 100%, after which the client continues seeding if `--seed` is provided.

