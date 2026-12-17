# Tad-FT — Phase Plan & Progress

Staged plan for Tad-FT (Tad File Transfer). Each phase ends with something that **builds on all
platforms, runs, and is covered by tests**. Tick items as they are done; add short notes under a phase
when a decision is made or something non-obvious is learned.

**Platforms**

| Platform | Role | Toolchain | vcpkg triplet |
|---|---|---|---|
| Windows | Primary dev machine | clang-cl + MSVC STL | `x64-windows-static-md` |
| macOS (Apple Silicon) | Second dev machine | Apple Clang + libc++ | `arm64-osx` |
| Linux | CI build + server deployment target | GCC + libstdc++ | `x64-linux` |

Three compilers and three standard libraries: each catches portability bugs the others miss. A local
Linux environment (Docker on the Mac, WSL on D:, or the VPS) is required by Phase 6 at the latest.

**Current phase:** 0 — Foundation

| # | Phase | Status |
|---|---|---|
| 0 | Foundation: vcpkg, project skeleton, multi-platform builds | ⏳ In progress |
| 1 | `tad::protocol`: messages, binary encoding, framing | ⬜ Not started |
| 2 | Control plane: server ↔ agent over TCP, CLI ↔ agent IPC | ⬜ Not started |
| 3 | File transfer through the TCP relay, with resume | ⬜ Not started |
| 4 | Encryption: identities, handshake, end-to-end + control channel | ⬜ Not started |
| 5 | `tad::transport`: own reliable-UDP library (sans-I/O) | ⬜ Not started |
| 6 | UDP relay data path (CGNAT-friendly) | ⬜ Not started |
| 7 | Productionize: config, logging, services, deployment | ⬜ Not started |

Key decisions (see `CLAUDE.md` for details): relay-only data path (clients behind CGNAT), own reliable
UDP transport, recovery = resume after disconnect/restart, Windows + macOS + Linux (CI) support,
libsodium for crypto, vcpkg for dependencies (listed in [DEPENDENCIES.md](DEPENDENCIES.md)).

**Internal libraries**

| Library | Responsibility | Depends on | Created in |
|---|---|---|---|
| `tad::common` | Small shared types: error/result type, byte views, bounds-checked byte reader/writer | — | Phase 0 |
| `tad::protocol` | Message definitions, encoding/decoding, framing | `common` | Phase 0 |
| `tad::net` | Asio sockets and timers; carries `protocol` frames, drives `transport` from Phase 6 | `common`, `protocol`, `transport` (from Phase 6) | Phase 2 |
| `tad::transfer` | Splitting files into chunks, manifests, verification, resume state | `common`, `protocol`, `crypto` | Phase 3 |
| `tad::crypto` | Safe wrapper over libsodium: hashes, keys, encryption | `common` | Phase 3 |
| `tad::transport` | Reliable UDP logic: sequence numbers, ACKs, retransmission | `common` | Phase 5 |

Apps (created in Phase 2, linking each library once it exists): `tadft-server` uses `net`, `protocol` and
`crypto`; `tadftd` uses all six; `tadft` uses `net` and `protocol`.

Rules:
- No dependency cycles. If two libraries seem to need each other, move the shared part to `common` or let
  the app connect them.
- `transfer` must not depend on `net`, and `protocol` and `transport` must not depend on each other.
- `common` stays free of third-party libraries. Logging and config are set up in the apps.
- `common`, `protocol`, `crypto` and `transport` do no I/O. `transfer` reads and writes files but does no
  network I/O.

**Library layout** (decided 2026-12-17): each library has its own folder under `libs/tad/`, with headers
and sources side by side:

```
libs/
├── CMakeLists.txt          (one file defines every library)
└── tad/
    ├── common/
    │   ├── byte_writer.h
    │   └── byte_writer.cpp
    └── protocol/
        └── ...
```

- One `libs/CMakeLists.txt` defines all libraries through a helper function. Each library is still its own
  CMake target.
- `libs` is the include directory of every library, and includes always use the full path:
  `#include "tad/common/byte_writer.h"`. Never use a bare `"byte_writer.h"` or a relative `"../common/..."`.
- Accepted tradeoff: every library can find every header, so the compiler does **not** block forbidden
  includes. Two things cover for it: a CI check that searches for forbidden includes, and per-library test
  executables that link only the library under test (a call into an unlinked library fails at link time).
- Alternatives considered:
  - `libs/<name>/tad/<name>/`: the compiler blocks forbidden includes, but folder names are repeated.
  - `libs/tad/<name>/include/`: includes lose the library name (`"error.h"`), so two libraries with the
    same file name become ambiguous.

---

## Phase 0 — Foundation

**Goal:** an empty-but-real project structure that builds and tests on Windows, macOS and Linux (CI),
with all dependencies coming from vcpkg.

Dependencies & presets
- [x] `vcpkg.json` manifest with `builtin-baseline`; GoogleTest moved from FetchContent to vcpkg
- [x] Presets use the vcpkg toolchain file; per-platform presets (`windows-*`, `macos-*`, `linux-*`)
      with explicit compilers and triplets
- [x] Windows: vcpkg clone + `VCPKG_ROOT` set
- [x] Windows: build actually uses the clone — `CMAKE_TOOLCHAIN_FILE` in `CMakeCache.txt` must point
      into `VCPKG_ROOT`, not Visual Studio's bundled vcpkg (see notes)
- [x] macOS: Xcode Command Line Tools, Homebrew `cmake ninja pkg-config`, vcpkg clone + `VCPKG_ROOT`
      visible to VS Code (see notes)

Repository hygiene
- [x] `.gitattributes` with `* text=auto eol=lf`
- [x] `.gitignore` covers `vcpkg_installed/` (created at the repo root when vcpkg runs from the command
      line in manifest mode)
- [x] `launch.json` debug configs per platform: `cppvsdbg` (Windows), LLDB (macOS)

Project structure
- [ ] Remove the `gcd` demo code (or keep it only until the first real library exists)
- [ ] Skeleton for `libs/tad/common` and `libs/tad/protocol`, each with a `tad::*` alias and the warnings
      target linked `PRIVATE`, using the layout above. The other libraries and the apps are created in the
      phase that needs them.
- [ ] Per-library test executables registered with CTest, each linking only the library it tests
- [ ] CI check that fails on includes the dependency table doesn't allow (once `protocol` exists)

Platforms
- [x] Windows: builds warning-clean, tests pass
- [x] macOS: builds warning-clean, tests pass
- [x] CI (GitHub Actions, `.github/workflows/debug-build-check.yml`): Linux (GCC), Windows (clang-cl) and
      macOS (Apple Clang) build and run tests on pull requests to `main` and pushes to `main`

**Done when:** from a fresh clone, configure + build + `ctest` succeed on Windows and macOS with only
`VCPKG_ROOT` set beforehand, and the Linux CI job is green.

Notes:
- 2026-12-15 — vcpkg integrated (commit `6114f2f`), baseline `40e3fc79` = vcpkg clone HEAD. Windows
  build/tests pass, but the toolchain resolves to VS's bundled vcpkg.
- 2026-12-16 — Root cause (the earlier "stale VS Code environment" diagnosis was wrong): CMake Tools
  loads the VS developer environment for `"strategy": "external"` presets, and VS's `vcpkg-init.cmd`
  unconditionally sets `VCPKG_ROOT` to the bundled copy, so `$env{VCPKG_ROOT}` expands to it. Fix:
  uninstall VS component "vcpkg package manager" (`Microsoft.VisualStudio.Component.Vcpkg`), or override
  `toolchainFile` in a gitignored `CMakeUserPresets.json`; then fresh configure and check the
  `-DCMAKE_TOOLCHAIN_FILE=` argument in the CMake Tools output. Also fix `"toolset"` → `"host=x64"`
  (CMake Tools warns about `"x64"`).
- 2026-12-16 — Resolved: VS "vcpkg package manager" component uninstalled; toolchain now resolves to the
  clone; toolset fixed to `host=x64`. Windows build warning-clean, 5/5 tests pass.
- 2026-12-16 — `.gitattributes` added, index renormalized (no CRLF in index; commit `17147a6`).
  `launch.json` has LLDB (`cppdbg` + `MIMode: lldb`) and `cppvsdbg` configs. macOS toolchain + vcpkg set
  up and `macos-debug` configures (reported by user). Gotcha: macOS GUI apps don't read `~/.zshrc`; VS Code
  must inherit `VCPKG_ROOT` (quit with Cmd+Q and relaunch from a terminal, or export it in `~/.zshenv`).
- 2026-12-16 — First macOS build caught shared code using MSVC-only predefined macros (`_MSC_VER`,
  `_MSVC_LANG`) in `main.cpp` → compile error under Apple Clang. Fixed by making `main.cpp` a thin app
  over `tad::gcd` (commit `9db9fb5`). Windows and macOS: build clean, 5/5 tests pass.
- 2026-12-16 — CI passes on all three platforms (reported by user). Lessons:
  - CI checks out vcpkg at the `builtin-baseline` commit read from `vcpkg.json`; an older vcpkg checkout
    doesn't know the versions the baseline asks for.
  - Plain `cmake --preset` ignores `"strategy": "external"`, so Windows needs `msvc-dev-cmd`. It may
    overwrite `VCPKG_ROOT`, so set `VCPKG_ROOT` after it.
  - Use Visual Studio's own clang-cl (`VC\Tools\Llvm\x64\bin`). The runner's standalone LLVM 20 came first
    on PATH and was too old for the MSVC STL (`STL1000`, needs Clang 22+).
- macOS replaces local WSL as the second dev platform (storage constraints on the Windows machine);
  Linux coverage comes from CI until a local Linux environment is needed (Phase 6).
- 2026-12-17 — Library layout decided: `libs/tad/<name>/`, headers and sources side by side, one shared
  `libs/CMakeLists.txt` (see "Library layout" above). The global `include/` and `src/` folders go away with
  the `gcd` demo.

## Phase 1 — `tad::protocol`

**Goal:** a pure (no I/O) library defining every message and its binary encoding, fully unit-tested.

- [ ] Byte buffer helpers in `tad::common` (`tad::transport` needs them too): writer/reader for fixed-width
      integers in network byte order, bytes, strings (length-prefixed), with bounds checks on every read
- [ ] Message framing for stream transports: length-prefixed frames, max frame size, partial-read handling
- [ ] Message header: protocol version, message type, request/correlation id
- [ ] Control messages: register/hello, heartbeat, peer list request/response, error
- [ ] CLI ↔ agent messages: status, peers (more added as features need them)
- [ ] Round-trip tests (encode → decode) for every message type
- [ ] Malformed-input tests: truncated data, oversized lengths, unknown types/versions — must fail
      cleanly, never crash or over-read

**Done when:** every message type round-trips; fuzz-like malformed inputs are rejected safely.

Notes:
- Never `memcpy`/`reinterpret_cast` structs onto the wire (padding, endianness, ABI). Encode field by field.
- All network input is untrusted.

## Phase 2 — Control plane

**Goal:** agents connect to the server over TCP, register, stay alive, and list peers; the CLI talks to
the local agent.

- [ ] Create `libs/tad/net` and `apps/{server,agent,cli}`; add Asio, CLI11 and spdlog to `vcpkg.json`
- [ ] `tad::net`: Asio `io_context` wrapper, TCP connection class with safe async lifetime
      (`std::enable_shared_from_this`), framed read/write using `tad::protocol`
- [ ] Server: accept connections, peer registry (add/remove on connect/disconnect), heartbeat timeouts
- [ ] Agent: connect, register, heartbeat, **reconnect with backoff** after disconnect
- [ ] Local IPC (start with loopback TCP + token file, behind an interface; named pipe / Unix socket later)
- [ ] CLI: `tadft status`, `tadft peers` (CLI11)
- [ ] Logging (spdlog) in server and agent
- [ ] Integration test: server + 2 agents in-process or as processes on localhost

**Done when:** two agents on different machines see each other via `tadft peers`, and survive a server
restart by reconnecting.

## Phase 3 — File transfer through the TCP relay, with resume

**Goal:** send a file from agent A to agent B via the server, correctly and resumably. The transfer logic
(`tad::transfer`) must be **transport-agnostic** so Phase 6 can swap TCP for UDP.

- [ ] Create `libs/tad/transfer` and `libs/tad/crypto` (hashing only for now); add libsodium to `vcpkg.json`, after
      installing its build tools on macOS and in CI (see [DEPENDENCIES.md](DEPENDENCIES.md))
- [ ] Transfer offer/accept flow between agents (relayed by server)
- [ ] File manifest: name, size (`uint64_t`), chunk size, per-chunk hash, whole-file hash
- [ ] Chunked streaming read/write (never load a whole file); disk I/O off the event-loop thread
- [ ] Server relays transfer messages between the two agents' control connections
- [ ] Integrity: verify every chunk hash on receipt and the whole-file hash at the end
- [ ] Resume state persisted on the receiver (bitmap/set of received chunks + manifest); survives agent
      restart and disconnects; sender re-sends only missing chunks
- [ ] Write to a temp file, atomically rename on completion
- [ ] CLI: `tadft send <peer> <file>`, `tadft transfers`, `tadft cancel`
- [ ] Tests: chunking/manifest unit tests; resume after simulated interruption; non-ASCII filenames
      (Windows UTF-16 paths ↔ UTF-8 on the wire)
- [ ] Cross-platform filename rules: macOS (default APFS) and Windows are case-insensitive — handle
      `Report.txt` vs `report.txt` collisions; macOS may return names in a different Unicode
      normalization (NFD vs NFC) — normalize names on the wire (e.g. NFC); reject names invalid on the
      receiver (Windows reserved names/characters)

**Done when:** a multi-GB file transfers between two machines, survives killing either agent mid-way,
and the result is byte-identical.

## Phase 4 — Encryption

**Goal:** the relay never sees plaintext; agents authenticate each other and the server.

- [ ] Extend `tad::crypto`: RAII wrappers for keys (wiped on destruction), `sodium_init` called once
- [ ] Long-term identity keypairs per agent (and server), stored securely on disk
- [ ] Authenticated key exchange for the control channel (agent ↔ server)
- [ ] End-to-end handshake between agents through the relay (Noise `IK`/`XX` as reference design)
- [ ] Chunk encryption (e.g. `crypto_secretstream` or AEAD per chunk with unique nonces)
- [ ] Peer trust model: pin keys on first use and/or `tadft trust <peer>`; detect key changes
- [ ] Tests: tampered/replayed/reordered ciphertext is rejected; wrong key fails cleanly

**Done when:** a packet capture on the server shows no plaintext file data or metadata beyond routing.

Notes:
- Do not design new primitives; only compose libsodium's high-level APIs.

## Phase 5 — `tad::transport`: reliable UDP (sans-I/O)

**Goal:** a pure state-machine library providing reliable, ordered, flow-controlled delivery over
datagrams, testable without sockets.

- [ ] Create `libs/tad/transport`
- [ ] API shape: feed datagrams + current time in; get datagrams to send, delivered data, and next
      timer deadline out (no sockets, no clocks, no threads inside)
- [ ] Segmentation: payloads split into MTU-safe packets (~1200 bytes UDP payload), reassembly
- [ ] Sequence numbers, ACK + selective ACK (SACK) ranges, duplicate detection
- [ ] Retransmission timeout from RTT estimation (SRTT/RTTVAR style), exponential backoff
- [ ] Sliding window / flow control; basic congestion control (e.g. AIMD)
- [ ] Connection lifecycle: open, keepalive, idle timeout, close
- [ ] Simulated-network test harness: configurable loss, duplication, reordering, delay, bandwidth;
      deterministic with a fake clock and seeded RNG
- [ ] Throughput/behaviour tests under 0%, 5%, 20% loss

**Done when:** the simulator shows correct, complete, in-order delivery under heavy loss/reordering, and
reasonable throughput on a clean link.

## Phase 6 — UDP relay data path

**Goal:** file data flows agent → server → agent over UDP using `tad::transport`, with TCP relay as
fallback.

- [ ] Server UDP relay: map authenticated sessions to agents' current UDP endpoints; forward datagrams
- [ ] Endpoint learning: identify agents by an authenticated session id in each packet, **not** by source
      address alone (CGNAT may change the public port)
- [ ] NAT keepalives: agents send periodic packets (CGNAT UDP mappings can expire in ~30 s idle)
- [ ] Agent data path switches to UDP transport when available; falls back to the TCP relay if UDP is
      blocked
- [ ] Encryption from Phase 4 applied end-to-end on the UDP path
- [ ] Server-side limits: per-session rate limiting, max sessions, drop unauthenticated traffic
- [ ] Platform-specific socket options behind `tad::net` interfaces: don't-fragment / PMTU
      (`IP_MTU_DISCOVER` on Linux, `IP_DONTFRAG` on macOS, `IP_DONTFRAGMENT` on Windows); batched I/O
      (`sendmmsg`/`recvmmsg`) is Linux-only — optional optimization with a portable fallback
- [ ] Local Linux environment set up (Docker on the Mac, WSL on D:, or the VPS)
- [ ] Real-world test over a lossy/slow link (or network emulation, e.g. `tc netem` on Linux)

**Done when:** transfers between two CGNAT'd clients work over UDP relay, outperform the TCP relay on a
lossy link, and fall back to TCP when UDP is blocked.

## Phase 7 — Productionize

**Goal:** something pleasant to run every day on all machines.

- [ ] Config files (toml++) for server and agent; sensible defaults; CLI overrides
- [ ] Structured logging, log levels, log rotation
- [ ] Run as a service: Windows service, systemd unit on Linux, launchd agent on macOS
- [ ] Proper local IPC: named pipe (Windows) / Unix domain socket (Linux, macOS) with OS access control
- [ ] Server deployment on a Linux host (packaging or container), firewall/ports documented
- [ ] Release builds, versioning, protocol version negotiation between old/new agents
- [ ] User docs: install, configure, common commands

---

## Backlog / out of scope for now

- Direct P2P via NAT hole punching (impractical behind CGNAT; relay-only by decision)
- Forward error correction (recovery is handled by resume + retransmission)
- Multiple relays / server federation
- GUI
