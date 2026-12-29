# Tad-FT — Phase Plan & Progress

Staged plan for Tad-FT (Tad File Transfer). Phases are **features**. Each one delivers something that works end to
end: it **builds on all platforms, runs, and is covered by tests**. Within a phase, tasks are grouped by component
(libraries, then server, agent and CLI), and a library only gains code when a feature needs it. Tick items as they are
done; add short notes under a phase when a decision is made or something non-obvious is learned.

The role of each program and how they talk to each other is described in [ARCHITECTURE.md](infrastructure/ARCHITECTURE.md).

**Platforms**

| Platform | Role | Toolchain | vcpkg triplet |
|---|---|---|---|
| Windows | Primary dev machine | clang-cl + MSVC STL | `x64-windows-static-md` |
| macOS (Apple Silicon) | Second dev machine | Apple Clang + libc++ | `arm64-osx` |
| Linux | CI build + server deployment target | GCC + libstdc++ | `x64-linux` |

Three compilers and three standard libraries: each catches portability bugs the others miss. A local
Linux environment (Docker on the Mac, WSL on D:, or the VPS) is required by Phase 6 at the latest.

**Current phase:** 1 — Connect and register

| # | Phase | Status |
|---|---|---|
| 0 | Foundation: vcpkg, project skeleton, multi-platform builds, byte reader/writer | ✅ Done (2026-12-23) |
| 1 | Connect and register: agent ↔ server connection, `tadft status` | ⏳ In progress |
| 2 | List peers: `tadft peers` | ⬜ Not started |
| 3 | Send and get a file through the relay: `tadft send <peer> <file>`, `tadft get <peer> <path>` | ⬜ Not started |
| 4 | Resume and robustness: interrupted transfers continue, `tadft transfers`, `tadft cancel` | ⬜ Not started |
| 5 | Encryption: identities, authenticated server connection, end-to-end encryption | ⬜ Not started |
| 6 | Transfers over UDP: own reliable-UDP library, UDP relay, TCP fallback | ⬜ Not started |
| 7 | Productionize: config files, services, deployment | ⬜ Not started |

Key decisions (see `CLAUDE.md` and [ARCHITECTURE.md](infrastructure/ARCHITECTURE.md)): relay-only data path (clients behind CGNAT),
**push model** (`tadft send <peer> <file>`, like Taildrop or `scp`; nothing is published or announced) plus an
`scp`-style **get** from the peer's shared folder (`tadft get <peer> <path>`),
**self-hosted trust domain** (each user runs their own server; every agent on it is trusted, so received files are
accepted automatically), agents named after the machine's hostname, no admin CLI for the server (configuration
and logs only), own reliable UDP transport, recovery = resume after disconnect/restart,
Windows + macOS + Linux (CI) support, libsodium for crypto, vcpkg for dependencies (listed in
[DEPENDENCIES.md](DEPENDENCIES.md)).

**Rules for every phase**
- Every new protocol message gets a round-trip test (encode → decode) and malformed-input tests (truncated data,
  oversized lengths, unknown types): it must fail cleanly, never crash or over-read.
- All network input is untrusted, including messages relayed from another agent.
- Never `memcpy`/`reinterpret_cast` structs onto the wire (padding, endianness, ABI). Encode field by field.
- Within a phase, a good working order is: protocol messages first (they are the contract), then server, agent, CLI.

**Internal libraries**

| Library | Responsibility | Depends on | Created in |
|---|---|---|---|
| `tad::common` | Small shared types: error/result type, byte views, bounds-checked byte reader/writer | — | Phase 0 |
| `tad::protocol` | Message definitions, encoding/decoding, framing | `common` | Phase 1 |
| `tad::net` | Asio sockets and timers; carries `protocol` frames, drives `transport` from Phase 6 | `common`, `protocol`, `transport` (from Phase 6) | Phase 1 |
| `tad::transfer` | Reading/writing files in chunks, hashes, manifests, resume state | `common`, `protocol`, `crypto` | Phase 3 |
| `tad::crypto` | Safe wrapper over libsodium: hashes, keys, encryption | `common` | Phase 3 |
| `tad::transport` | Reliable UDP logic: sequence numbers, ACKs, retransmission | `common` | Phase 6 |

Apps (created in Phase 1, linking each library once it exists): `tadft-server` uses `net`, `protocol` and
`crypto`; `tadftd` uses all six; `tadft` uses `net` and `protocol`.

Rules:
- No dependency cycles. If two libraries seem to need each other, move the shared part to `common` or let
  the app connect them.
- `transfer` must not depend on `net`, and `protocol` and `transport` must not depend on each other.
- `common` stays free of third-party libraries. Logging and config are set up in the apps.
- `common`, `protocol`, `crypto` and `transport` do no I/O. `transfer` reads and writes files but does no
  network I/O.
- Write code where a feature needs it. Move it into a library when a second program needs it, or when it is pure
  logic worth testing on its own.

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
with all dependencies coming from vcpkg, plus the byte reader/writer every message will be built on.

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
- [x] `libs/tad/common` with a `tad::common` alias and the warnings target linked `PRIVATE`, using the layout above
- [x] Per-library test executable for `common` (`tad_ft_common_tests`, links only `tad::common`)
- [x] Remove the `gcd` demo code (top-level `include/`, `src/`, `tad_ft_core`, `tad_ft_app`, its tests)

`tad::common` byte helpers
- [x] `ByteWriter`: `u8`/`u16`/`u32`/`u64` in network byte order (big-endian), with tests
- [x] `ByteReader`: non-owning view, `u8`/`u16`/`u32`/`u64` returning `std::optional`, bounds-checked, a failed read
      leaves the position unchanged; tests including round trips with `ByteWriter`

Platforms
- [x] Windows: builds warning-clean, tests pass
- [x] macOS: builds warning-clean, tests pass
- [x] CI (GitHub Actions, `.github/workflows/debug-build-check.yml`): Linux (GCC), Windows (clang-cl) and
      macOS (Apple Clang) build and run tests on pull requests to `main` and pushes to `main`

**Done when:** from a fresh clone, configure + build + `ctest` succeed on Windows and macOS with only
`VCPKG_ROOT` set beforehand, the Linux CI job is green, `ByteReader` is tested, and the `gcd` demo is gone.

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
- 2026-12-17 — `ByteWriter` (`u8`–`u64`, shared `append_big_endian` template in an anonymous namespace) with
  24 tests; deliberately broken variants (wrong shift, truncated `u64`, little-endian, zero skipped) are each
  caught (commit `a62b944`).
- 2026-12-18 — Plan restructured from library-based phases to feature-based phases (old Phase 1
  `tad::protocol` is spread over the features that need each message). Push model and "no server CLI"
  decided; see [ARCHITECTURE.md](infrastructure/ARCHITECTURE.md). Later the same day: agents are named after the hostname;
  each user self-hosts a server, every agent on it is trusted, and received files are accepted automatically.
  Agents join with a join key from the server's config; a duplicate name is rejected.
- 2026-12-18 — `ByteReader` (non-owning view, `std::optional` reads, private `read_big_endian` member
  template) with 12 tests, 3 of them edge cases added in review (empty input, a view into the middle of a larger
  buffer, round trip with `ByteWriter`). Deliberately broken variants (position never advances, little-endian,
  off-by-one bounds check, position moved on failure, bounds check removed) are each caught. 36/36 tests pass.
- 2026-12-21 — `gcd` demo removed (commit `8dc45ea`); `tad_ft_common_tests` is the only test program. A fresh clone
  of that commit configures, builds with warnings as errors and passes 31/31 tests on Windows. Phase 0 is done once
  CI is green on all three platforms.
- 2026-12-23 — **Phase 0 done.** Checked on Windows at commit `db31810`: configure with `windows-debug` uses the
  vcpkg clone (`CMAKE_TOOLCHAIN_FILE` points into `VCPKG_ROOT`), the build has no warnings, and 63/63 tests pass.
  Marked done at the user's request. macOS and CI were not re-checked here (`gh` isn't installed on this machine);
  CI ran on PR #2 before it was merged into `main`.

## Phase 1 — Connect and register

**Goal:** an agent connects to the server, registers under a name, stays connected, and reconnects after
losing the server. `tadft status` shows the result.

Libraries
- [ ] Create `libs/tad/protocol`, `libs/tad/net` and `apps/{server,agent,cli}`; add Asio, CLI11 and spdlog to
      `vcpkg.json`
- [ ] CI check that fails on includes the dependency table doesn't allow
- [x] `common`: length-prefixed strings and raw bytes in `ByteWriter`/`ByteReader` (names need them)
- [ ] `protocol`: framing for stream transports (magic value, length prefix, max frame size, partial-read handling)
- [x] `protocol`: frame header (length, type, flags, request id; spec in [PROTOCOL.md](infrastructure/PROTOCOL.md) 7.2); type ranges
      and the per-connection range check (7.3)
- [x] `protocol`: `Hello`/`Welcome` (agent name, join key, protocol version), `Status` with its codes, `Ping`/`PingAck`,
      `Goodbye` (PROTOCOL.md 7.5, 7.6)
- [x] `protocol`: CLI ↔ agent `IpcHello`, `AgentInfoRequest`/`AgentInfoResponse`
- [ ] `net`: Asio `io_context` wrapper, acceptor, TCP connection class with safe async lifetime
      (`std::enable_shared_from_this`), framed read/write, timers

Server
- [ ] Listen on a configured port (command-line option for now)
- [ ] Registry: add an agent on `Hello`, remove it on disconnect or heartbeat timeout
- [ ] Join key: read it from the server's options; reject a `Hello` with a wrong or missing key
- [ ] Reject a `Hello` whose name is already registered ("name already in use")
- [ ] Logging (spdlog): connects, registrations, disconnects, protocol errors

Agent
- [ ] Agent name = the machine's hostname (e.g. `DESKTOP-ABC1234`); Asio has `asio::ip::host_name()`
- [ ] Connect to the configured server, send `Hello` with the name and join key, send heartbeats
- [ ] **Reconnect with backoff** after a disconnect
- [ ] Local IPC endpoint for the CLI (loopback TCP + token file to start, behind an interface)
- [ ] Answer `AgentInfoRequest`: connection state, server address, own name, last rejection reason (wrong join key,
      name in use)
- [ ] Logging (spdlog)

CLI
- [ ] `tadft status`
- [ ] A clear error when the agent isn't running

Tests
- [x] Framing: frames split across reads, several frames in one read, oversized length rejected
- [ ] Integration: server + agent on localhost; the agent re-registers after the server restarts
- [ ] Integration: a wrong join key and a duplicate name are both rejected with a clear error

**Done when:** an agent on another machine registers with the server, `tadft status` shows it connected, and it
reconnects by itself after a server restart.

Notes:
- 2026-12-22 — `write_bytes`/`write_string` and `read_bytes`/`read_string`: `u32` length, then the data (strings are
  UTF-8 bytes). Shared private helpers `write_length` (throws `std::length_error` above 1 MiB, before writing
  anything) and `read_length` (checks the length against `remaining()`, restores the position on failure). The
  1 MiB limit lives in `byte_writer.cpp` until `protocol` has code, then moves there. 63 tests pass; broken variants
  (no position restore, off-by-one bound, string not advancing) are each caught.
- 2026-12-23 — Frame layout decided (spec in [PROTOCOL.md](infrastructure/PROTOCOL.md) 7.2): 7-byte header `u24` length, `u8` type,
  `u8` flags, `u16` request id; the length counts only the payload; payload at most 1 MiB, fixed; unknown flag bits
  ignored during development. Consequence for code: the 1 MiB limit belongs to the **frame** (the whole payload), so
  a field-level check in `ByteWriter` alone can't enforce it.
- 2026-12-23 — Message types decided (PROTOCOL.md 7.3–7.6): `u8` types in ranges by reader (connection basics,
  handshake, agent ↔ server, agent ↔ agent, CLI ↔ agent), each connection accepting only its ranges; a relay envelope
  (`RelayTo`/`RelayFrom`) instead of translating request ids; one generic `Status` reply with grouped `u16` codes,
  which replaces `Error`, `TransferReject` and `GetReject`; heartbeat as `Ping`/`PingAck`; `Goodbye` kept for now.
  The CLI pair became `AgentInfoRequest`/`AgentInfoResponse` so it doesn't clash with `Status`. The protocol version
  travels in `Hello`/`IpcHello`, not in the frame header.
- 2026-12-23 — [FLOWS.md](infrastructure/FLOWS.md) written: registration, `tadft status` and `tadft peers` step by step with their
  failure cases; 32 proposals (P1–P32: timeouts, close rules, backoff, IPC file, new status codes) wait for a decision.
- 2026-12-24 — Request ids and closing rules decided (PROTOCOL.md 7.7): a response carries its request's id, no
  odd/even rule, 0 is an ordinary id; every protocol error (P1–P4, unsupported version) gets a `Status`, then the
  connection closes; bytes left over in a payload are `MALFORMED`. Still open for Phase 1: PROTOCOL.md 7.9.
- 2026-12-24 — Frame layer fully specified. Every connection starts with the magic value `TADF`, sent by the opening
  side (PROTOCOL.md 7.8); a request id is reused only after its response; the server doesn't answer a successful
  `RelayTo`; a bad frame inside an envelope never closes the receiver's server connection (P33).
- 2026-12-24 — Docs reorganized by the user: background in `docs/base/`, the design in `docs/infrastructure/`.
- 2026-12-25 — Frame layer implemented: `Frame`, `FrameDecoder` (`feed`/`next`, sticky `FrameTooLarge`) and
  `FrameEncoder` in `tad::protocol`, on new `u24` and raw-byte helpers in `common`. The limit is now `MaxPayloadSize` in
  `common/constants.h`. 102 tests pass on Windows (debug). Left in the framing item: the magic value, which the
  accepting side checks before it uses the decoder.
- 2026-12-28 — `MessageCodec` implemented for all nine Phase 1 messages: each message lists its fields once in
  `fields()`, and generic `encode<T>`/`decode<T>` do the rest. `decode` returns `std::optional` (empty = `MALFORMED`);
  the caller matches the frame's type with a `switch`. 119 tests pass on Windows (debug).
- 2026-12-28 — Range check implemented: `is_type_allowed(connection, type)` in `protocol/type_range.h`, `constexpr`,
  checked for all 256 types on each connection kind. `ProtocolSignatureCode` holds the magic value. What's left of
  `protocol` for Phase 1 is only the use of that value, in `net`.
- 2026-12-28 — Connection limits decided before starting `net` (P5, P9, P11; PROTOCOL.md 7.7): a started frame must
  complete within 30 s, a connection with more than 4 MiB queued for sending is closed, and closing is graceful (last
  frame, `shutdown`, read and discard for up to 2 s). The first two close at once,
  without the graceful part, and the 2 s also cover sending the last frame (P34).

## Phase 2 — List peers

**Goal:** `tadft peers` lists the agents currently connected to the server (your assignment's `list`).

- [ ] `protocol`: `PeerListRequest`/`PeerListResponse` (name, connected since), CLI ↔ agent equivalents
- [ ] Server: answer from the registry
- [ ] Agent: forward the CLI's request to the server and return the answer
- [ ] CLI: `tadft peers`
- [ ] Integration test: server + 2 agents see each other

**Done when:** two agents on different machines see each other via `tadft peers`.

## Phase 3 — Send and get a file through the relay

**Goal:** `tadft send <peer> <file>` delivers a file from agent A to agent B through the server, verified,
assuming nothing is interrupted. `tadft get <peer> <path>` does the same in the other direction: A asks B for a file
from B's shared folder. The transfer logic (`tad::transfer`) must be **transport-agnostic** so Phase 6 can swap TCP
for UDP.

Build `send` first. `get` is a request that makes the other agent run a normal send, so it adds a request
message, path checks and one CLI command, not a second transfer path.

Libraries
- [ ] Create `libs/tad/transfer` and `libs/tad/crypto` (hashing only for now); add libsodium to `vcpkg.json`, after
      installing its build tools on macOS and in CI (see [DEPENDENCIES.md](DEPENDENCIES.md))
- [ ] `protocol`: relay envelope `RelayTo`/`RelayFrom` (PROTOCOL.md 7.4)
- [ ] `protocol`: `TransferOffer` (name, size as `uint64_t`, whole-file hash), `TransferAccept` (a refusal is a
      `Status` with a 300-range code),
      `Chunk`, `TransferComplete`/`TransferFailed`; every agent-to-agent message carries a transfer id
- [ ] `protocol`: `GetRequest` (path relative to the shared folder, UTF-8, `/` as separator); a refusal is a `Status`
      (not found, outside the shared folder, no shared folder); the resulting `TransferOffer` carries the request's
      id, so the requester can match it to its `get`
- [ ] `protocol`: CLI ↔ agent `SendRequest`, `GetRequest` and progress/result messages
- [ ] List a peer's shared files, across `protocol`, agent and CLI (decided 2026-12-24; design open, see
      [ARCHITECTURE.md](infrastructure/ARCHITECTURE.md) open question 5)
- [ ] `transfer`: chunked streaming read/write (never load a whole file), whole-file hash
- [ ] `transfer`: filename rules: reject names invalid on the receiver (path separators, `..`, Windows reserved
      names and characters); UTF-8 on the wire (Windows UTF-16 paths ↔ UTF-8)
- [ ] `transfer`: resolve a requested path inside the shared folder; reject absolute paths, drive letters, `..`,
      and anything that ends up outside the folder after following symlinks (see notes)

Server
- [ ] Route a `RelayTo` as a `RelayFrom`; **stamp the sender** from the registry (never from the message) so an agent
      can't claim to be someone else
- [ ] Reply with an error when the target agent isn't connected
- [ ] Backpressure: stop reading from A while the queue towards B is full (see NETWORKING.md section 6)

Agent
- [ ] Sender: offer, wait for accept, stream chunks, report progress to the CLI
- [ ] Receiver: accept automatically into an inbox folder (decided: every agent on the server is trusted); still
      reject what can't be stored (invalid name, not enough disk space); write to a temp file, verify the hash,
      atomically rename on completion; don't overwrite an existing file
- [ ] Shared folder from the agent's options, separate from the inbox (otherwise anyone could read what others sent
      you)
- [ ] Serving a `get`: check the path, then send the file to the requester as a normal send; answer a `Status`
      with the reason otherwise; log every request (who asked for what, allowed or not)
- [ ] Requesting a `get`: forward the CLI's request, accept the matching offer into the inbox, report progress
- [ ] Disk I/O off the event-loop thread

CLI
- [ ] `tadft send <peer> <file>` with progress and a clear failure reason
- [ ] `tadft get <peer> <path>`, with the same progress and failure output

Tests
- [ ] `transfer` unit tests: chunking, hashing, filename rules, non-ASCII names
- [ ] `transfer` unit tests for path checks: `../x`, `a/../../x`, `/etc/passwd`, `C:\x`, `\\server\share`, a
      symlink pointing out of the folder, a sibling folder whose name starts the same (`Shared` vs `SharedEvil`)
- [ ] Integration: server + 2 agents, the received file is byte-identical, for both `send` and `get`
- [ ] Integration: `get` of a missing file and of a path outside the shared folder both fail with a clear reason

**Done when:** a multi-GB file sent to an agent on another machine, and one fetched from it with `get`, arrive
byte-identical, memory use on the server and both agents stays flat during the transfer, and no `get` can read a
file outside the shared folder.

Notes:
- 2026-12-21 — `get` added (scp-style pull, decided by the user). Files are served only from one shared folder per
  agent. Nothing is published or indexed on the server. Listing a peer's shared files was added on 2026-12-24.
- Path checks: compare **path components**, not strings, since `"/Shared"` is a string prefix of `"/SharedEvil"`.
  `std::filesystem::weakly_canonical` resolves `..` and symlinks before the comparison. The file could still be
  swapped for a symlink between the check and the open; acceptable inside one trust domain, but worth knowing.

## Phase 4 — Resume and robustness

**Goal:** an interrupted transfer continues where it stopped, after a disconnect or a restart of either agent.

- [ ] `transfer`: manifest with chunk size and per-chunk hashes; verify every chunk on receipt
- [ ] `transfer`: resume state persisted on the receiver (received-chunk bitmap + manifest); survives agent restart
- [ ] `protocol`: resume messages (receiver reports what it has; sender sends only missing chunks)
- [ ] Agent: resume automatically after reconnecting; give up after a configurable time
- [ ] Cross-platform filename rules: macOS (default APFS) and Windows are case-insensitive — handle
      `Report.txt` vs `report.txt` collisions; macOS may return names in a different Unicode
      normalization (NFD vs NFC) — normalize names on the wire (e.g. NFC)
- [ ] CLI: `tadft transfers` (active and recent), `tadft cancel <id>`
- [ ] Tests: resume after a simulated interruption; a corrupted chunk is detected and re-sent

**Done when:** a multi-GB transfer survives killing either agent mid-way, and the result is byte-identical.

## Phase 5 — Encryption

**Goal:** the relay never sees plaintext; agents authenticate each other and the server.

Libraries
- [ ] Extend `tad::crypto`: RAII wrappers for keys (wiped on destruction), `sodium_init` called once
- [ ] Authenticated key exchange for the control channel (agent ↔ server)
- [ ] End-to-end handshake between agents through the relay (Noise `IK`/`XX` as reference design)
- [ ] Chunk encryption (e.g. `crypto_secretstream` or AEAD per chunk with unique nonces)

Server
- [ ] Long-term server keypair; agents are identified by their public key, not only by name
- [ ] The server is the trust authority: it tells agents the public keys of the other registered agents

Agent
- [ ] Long-term identity keypair, stored securely on disk
- [ ] Pin the server's key on first connection; use the peer keys the server provides; warn when a known peer's
      key changes

CLI
- [ ] Show key fingerprints in `tadft status` and `tadft peers`, for anyone who wants to check them by hand

Tests
- [ ] Tampered/replayed/reordered ciphertext is rejected; a wrong key fails cleanly

**Done when:** a packet capture on the server shows no plaintext file data or metadata beyond routing.

Notes:
- Do not design new primitives; only compose libsodium's high-level APIs.
- No per-peer `tadft trust` command: membership of the server is the trust decision (2026-12-18).

## Phase 6 — Transfers over UDP

**Goal:** file data flows agent → server → agent over UDP using the own reliable-UDP library, with the TCP relay
as fallback.

Part A — `tad::transport` (pure state machine, sans-I/O)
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

Part B — UDP relay data path
- [ ] Server UDP relay: map authenticated sessions to agents' current UDP endpoints; forward datagrams
- [ ] Endpoint learning: identify agents by an authenticated session id in each packet, **not** by source
      address alone (CGNAT may change the public port)
- [ ] NAT keepalives: agents send periodic packets (CGNAT UDP mappings can expire in ~30 s idle)
- [ ] Agent data path switches to UDP transport when available; falls back to the TCP relay if UDP is
      blocked
- [ ] Encryption from Phase 5 applied end-to-end on the UDP path
- [ ] Server-side limits: per-session rate limiting, max sessions, drop unauthenticated traffic
- [ ] Platform-specific socket options behind `tad::net` interfaces: don't-fragment / PMTU
      (`IP_MTU_DISCOVER` on Linux, `IP_DONTFRAG` on macOS, `IP_DONTFRAGMENT` on Windows); batched I/O
      (`sendmmsg`/`recvmmsg`) is Linux-only — optional optimization with a portable fallback
- [ ] Local Linux environment set up (Docker on the Mac, WSL on D:, or the VPS)
- [ ] Real-world test over a lossy/slow link (or network emulation, e.g. `tc netem` on Linux)

**Done when:** the simulator shows correct, complete, in-order delivery under heavy loss/reordering; transfers
between two CGNAT'd clients work over the UDP relay, outperform the TCP relay on a lossy link, and fall back to
TCP when UDP is blocked.

## Phase 7 — Productionize

**Goal:** something pleasant to run every day on all machines.

- [ ] Config files (toml++) for server and agent; sensible defaults; command-line overrides. The server has no
      admin CLI: configuration and logs only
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
- Publishing or announcing files for others to fetch (by decision; `tadft get` from the shared folder, and listing
  that folder, are in Phase 3)
- Admin CLI for the server (by decision)
- Sending whole folders (`scp -r` style)
- Store-and-forward to offline agents (the server never stores files)
- Multiple relays / server federation
- GUI
