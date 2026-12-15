# Tad-FT — Phase Plan & Progress

Staged plan for Tad-FT (Tad File Transfer). Each phase ends with something that **builds on Windows and
Linux, runs, and is covered by tests**. Tick items as they are done; add short notes under a phase when a
decision is made or something non-obvious is learned.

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
UDP transport, recovery = resume after disconnect/restart, Windows + Linux support, libsodium for crypto,
vcpkg for dependencies.

---

## Phase 0 — Foundation

**Goal:** an empty-but-real project structure that builds and tests on Windows and Linux, with all
dependencies coming from vcpkg.

- [ ] vcpkg installed (standalone clone), `VCPKG_ROOT` set on each dev machine
- [ ] `vcpkg.json` manifest with `builtin-baseline`; GoogleTest moved from FetchContent to vcpkg
- [ ] Presets use the vcpkg toolchain file; explicit triplet per platform
      (e.g. `x64-windows-static-md`, `x64-linux`)
- [ ] Remove the `gcd` demo code (or keep it only until the first real library exists)
- [ ] Skeleton targets: `libs/{common,protocol,crypto,transport,transfer,net}` and
      `apps/{server,agent,cli}`, each with `tad::*` alias, warnings target linked `PRIVATE`
- [ ] Per-library test executables registered with CTest
- [ ] Linux environment available (WSL Ubuntu or a Linux machine) with a Linux preset (GCC or Clang)
- [ ] Project builds warning-clean and tests pass on **both** Windows and Linux
- [ ] (Optional) CI building both platforms

**Done when:** `cmake --preset <platform-debug>`, build and `ctest` succeed on Windows and Linux from a
fresh clone, with only `VCPKG_ROOT` set beforehand.

## Phase 1 — `tad::protocol`

**Goal:** a pure (no I/O) library defining every message and its binary encoding, fully unit-tested.

- [ ] Byte buffer helpers: writer/reader for fixed-width integers in network byte order, bytes, strings
      (length-prefixed), with bounds checks on every read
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

**Done when:** a multi-GB file transfers between two machines, survives killing either agent mid-way,
and the result is byte-identical.

## Phase 4 — Encryption

**Goal:** the relay never sees plaintext; agents authenticate each other and the server.

- [ ] `tad::crypto`: RAII wrappers over libsodium (keys wiped on destruction, `sodium_init` once)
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
- [ ] Real-world test over a lossy/slow link (or network emulation, e.g. `tc netem` on Linux)

**Done when:** transfers between two CGNAT'd clients work over UDP relay, outperform the TCP relay on a
lossy link, and fall back to TCP when UDP is blocked.

## Phase 7 — Productionize

**Goal:** something pleasant to run every day on all machines.

- [ ] Config files (toml++) for server and agent; sensible defaults; CLI overrides
- [ ] Structured logging, log levels, log rotation
- [ ] Run as a service: Windows service, systemd unit on Linux
- [ ] Proper local IPC: named pipe (Windows) / Unix domain socket (Linux) with OS access control
- [ ] Server deployment on a Linux host (packaging or container), firewall/ports documented
- [ ] Release builds, versioning, protocol version negotiation between old/new agents
- [ ] User docs: install, configure, common commands

---

## Backlog / out of scope for now

- Direct P2P via NAT hole punching (impractical behind CGNAT; relay-only by decision)
- Forward error correction (recovery is handled by resume + retransmission)
- Multiple relays / server federation
- macOS support
- GUI
