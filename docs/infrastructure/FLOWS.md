# Tad-FT — Message flows and failure cases

Every CLI command, followed message by message from start to end, with what can go wrong at each step and how each
program handles it. [PROTOCOL.md](PROTOCOL.md) says what each message looks like on the wire. This document says
**when** each message is sent, what the receiver does with it, and what happens when it doesn't arrive or arrives
broken. [ARCHITECTURE.md](ARCHITECTURE.md) has the components and the overview flows.

Phases 1 and 2 are worked out in full. Phases 3 and 4 are outlines, to be turned into full tables when their phase
starts.

**Status labels.** Every handling in this document is one of:

- **decided**: with a reference to where it was decided.
- **proposed (Pn)**: a suggestion that isn't decided yet. All proposals are collected in
  [section 8](#8-decisions-to-make) to be accepted, changed or rejected.
- **open**: no proposal yet.

Request ids in the diagrams are illustrative: a response carries its request's id
([PROTOCOL.md](PROTOCOL.md) 7.7).

1. [Method](#1-method)
2. [Shared cases](#2-shared-cases)
3. [Phase 1: registration (agent ↔ server)](#3-phase-1-registration-agent--server)
4. [Phase 1: `tadft status` (CLI ↔ agent)](#4-phase-1-tadft-status-cli--agent)
5. [Phase 2: `tadft peers`](#5-phase-2-tadft-peers)
6. [Phase 3 outline: `tadft send` and `tadft get`](#6-phase-3-outline-tadft-send-and-tadft-get)
7. [Phase 4 outline: resume, `tadft transfers`, `tadft cancel`](#7-phase-4-outline-resume-tadft-transfers-tadft-cancel)
8. [Decisions to make](#8-decisions-to-make)

---

## 1. Method

### Seven questions for every arrow

For each message in a flow, ask:

| # | The message… | What to decide |
|---|---|---|
| 1 | **never arrives**: the sender died, or the connection dropped | Who notices, and after which timeout? |
| 2 | **arrives broken**: too large, malformed, field values out of range | Which `Status` code? Close the connection or keep it? |
| 3 | **arrives at the wrong time**: before `Hello`, after `Goodbye`, a response nobody asked for | What the state machine allows |
| 4 | **arrives twice** | Is handling it a second time harmless (idempotent)? |
| 5 | **arrives too late**: the requester already gave up | Drop it, since its request is no longer pending |
| 6 | comes from a **hostile** sender: lies, spoofing, floods, slow sending | Limits, deadlines, never trusting a field the server can check itself |
| 7 | **can't be acted on**: disk full, peer offline | Which `Status` code, and what the CLI shows |

### What TCP already rules out

Inside one TCP connection, bytes are never lost, reordered or duplicated, and accidental corruption is rare (TCP's
checksum is weak, which is one more reason for Phase 3's hashes and Phase 5's authenticated encryption). So:

- "never arrives" can only mean **the connection died** or **the other program is stuck**;
- "arrives twice" can only happen **across a reconnect**, when a program sends again what it isn't sure was handled;
- "arrives broken" means a **bug or a hostile sender**, not line noise.

Phase 6's UDP transport must give the layer above the same guarantees. Then nothing in this document changes when
the transport does.

### How the tables are laid out

Cases that apply to every message are written once, in [section 2](#2-shared-cases). Each feature's tables list only
the cases specific to it, in these columns:

| Column | Meaning |
|---|---|
| Case | What goes wrong |
| Detected by | Which program notices, and how (an error from the OS, a timeout, a check on the message) |
| Handling | What that program does |
| Code | The `Status` code sent, if any ([PROTOCOL.md](PROTOCOL.md) 7.5) |
| CLI shows | What the user sees, if anything |
| Label | decided / proposed (Pn) / open |

---

## 2. Shared cases

These apply to every connection: agent ↔ server and CLI ↔ agent.

### 2.1 Frames

| Case | Detected by | Handling | Code | Label |
|---|---|---|---|---|
| Part of a header or payload, then the connection closes | Reader: end of stream with bytes still buffered | Discard the partial frame; the connection is lost | — | decided (7.2) |
| `length` > 1 MiB | Reader, right after the 7-byte header | Send `Status` 5 (best effort) with the id from that header, then close. The next frame boundary is unknown, so the connection can't continue | 5 | decided (P1) |
| Type outside the connection's accepted ranges (including `0x00`) | Range check, before the payload is parsed | Send `Status` 3, then close. A correct peer never does this, so it's a bug or an attack | 3 | decided (P2) |
| Type inside an accepted range, but not defined | Decoder | Send `Status` 1, then close. A frame can only be processed if its type is defined | 1 | decided (P3) |
| Payload doesn't decode, or has bytes left over after its last field | Decoder | Send `Status` 2, then close | 2 | decided (P4) |
| Unknown flag bits | — | Ignore them | — | decided (7.2) |
| A frame has started, but the rest trickles in (one byte per minute) | Per-frame deadline: once a frame's first byte has arrived, the whole frame must arrive within 30 s | Close | — | decided (P5) |

The receive buffer is bounded without an extra rule. The reader handles one complete frame at a time, so it never
holds more than one frame (at most 1,048,583 bytes) plus one read.

### 2.2 Requests and responses

| Case | Detected by | Handling | Code | Label |
|---|---|---|---|---|
| A response whose request id matches no pending request (it arrived after its timeout, or it's bogus) | Requester's table of pending requests | Drop it, log at debug level, **never answer it**. Answering a response with a `Status` could start an endless exchange of errors between two programs | — | proposed (P6) |
| A response of the wrong type for its request (`Ping` answered with `Welcome`) | Requester | Handle as a malformed payload (P4) | 2 | proposed (P7) |
| No response within the timeout | Requester's timer | Fail the request. On agent → server: 10 s for `Hello`, 5 s for other requests. On CLI → agent: 10 s | — | proposed (P8) |
| A request id that is already pending is used again | — | The receiver doesn't check: it answers each request with the id it came with. Avoiding this is the requester's job | — | decided (7.7) |
| `Status` arrives as the answer to any request | — | Always valid, whatever the request was | — | decided (7.5) |

**Timeouts nest.** When one program waits on another that is itself waiting (CLI → agent → server), the outer timeout
must be longer than the inner one. Otherwise the CLI gives up with a generic "not responding" just before the agent
could have told it the real reason. That's why P8 has 10 s for the CLI and 5 s for the agent's requests to the
server.

### 2.3 Connections

| Case | Detected by | Handling | Label |
|---|---|---|---|
| Connect fails: refused, DNS failure, no route | OS error from connect | Depends on the caller (backoff for the agent, an error for the CLI) | decided |
| Connect hangs | Connect timeout, 10 s | Same as a failed connect | proposed (P16) |
| The peer closes cleanly (end of stream) at a frame boundary | Reader | Normal after `Goodbye`; otherwise log "connection lost". Every pending request on the connection fails | decided |
| Connection reset | OS error from read or write | Same as connection lost | decided |
| Half-open: the other side is gone, but no packet says so (laptop asleep, NAT forgot the mapping) | Only by silence: `PingAck` missing (agent), nothing received for 3 intervals (server), request timeout (CLI) | Close, handle as connection lost | decided (7.6), timeouts proposed |
| The peer stops reading, so frames queue up for sending | Size of the send queue | Above 4 MiB queued, close the connection. Phase 3 replaces this with backpressure for relayed data | decided (P9) |
| `Goodbye` received | Reader | Stop sending, close. Further frames are ignored. Pending requests fail with "connection closed" | decided (7.6) |

**Closing without losing the last frame.** A program that sends a `Status` and then closes at once can lose that
`Status`. If its receive buffer still holds unread bytes when it closes, most operating systems send a **reset**
instead of a normal close, and the peer may discard data it hasn't read yet, the `Status` included. So: send the
last frame, shut down the sending side (`shutdown`), keep reading and discarding for up to 2 s until the peer closes,
then close (decided, P11).

**When the peer has stopped cooperating** (decided, P34), a graceful close can hang: a peer that doesn't read never lets
the last frame out. So closing because of P5 or P9 skips the graceful part and closes at once, and in every other
close the 2 s cover the whole sequence, including sending the last frame.

`Goodbye.code` uses the same code table as `Status`, with 0 for a normal shutdown (P10).

### 2.4 Connection state machines

Each connection's state decides which message types are allowed. A type allowed on the connection but not in its
current state gets `Status` 3, then close (P2).

**Server, one connection from an agent**

```
            Hello ok (Welcome)
AWAIT_HELLO ─────────────────────► REGISTERED
     │                                 │
     │ bad Hello: Status, close        │ Goodbye, end of stream, error,
     │ no Hello within 10 s: close     │ silence for 3 ping intervals
     ▼                                 ▼
   CLOSED ◄─────────────────────────────┘   (registry entry removed)
```

| State | Accepted | Phase |
|---|---|---|
| `AWAIT_HELLO` | `Hello` only | 1 |
| `REGISTERED` | `Ping`, `PingAck`, `Status`, `Goodbye` | 1 |
| | `PeerListRequest` | 2 |
| | `RelayTo` | 3 |

**Agent, its connection to the server**

```
            backoff timer                  connected           Welcome
WAITING ─────────────────────► CONNECTING ───────────► HELLO_SENT ───────► REGISTERED
   ▲                               │                       │                  │
   └───────────────────────────────┴───────────────────────┴──────────────────┘
      connect failed / timed out, Status instead of Welcome, connection lost, PingAck missing
```

`AgentInfoResponse.state` reports these as 0 = not connected (`WAITING`), 1 = connecting (`CONNECTING` and
`HELLO_SENT`), 2 = registered.

**Agent, one connection from the CLI**

```
               IpcHello ok (Status 0)
AWAIT_IPC_HELLO ────────────────────► AUTHENTICATED ───► CLOSED
     │ wrong token, version, type: Status, close   (CLI closes when done)
     │ no IpcHello within 5 s: close
     ▼
   CLOSED
```

| State | Accepted | Phase |
|---|---|---|
| `AWAIT_IPC_HELLO` | `IpcHello` only | 1 |
| `AUTHENTICATED` | `AgentInfoRequest`, `Goodbye` | 1 |
| | peers request (`0x84`) | 2 |

The CLI side needs no state machine of its own: it sends one request, waits for one answer and closes.

---

## 3. Phase 1: registration (agent ↔ server)

### 3.1 Normal flow

```
tadftd                                             tadft-server
  │──── TCP connect ──────────────────────────────►│  state AWAIT_HELLO, 10 s deadline starts
  │──── magic "TADF" ─────────────────────────────►│  wrong bytes: close
  │──── Hello(id 1, version 1, name, join_key) ───►│  check version, key, name; add to registry
  │◄─── Welcome(id 1, version 1, ping 15 s) ───────│  state REGISTERED
  │                                                 │
  │──── Ping(id 2) ───────────────────────────────►│  every 15 s
  │◄─── PingAck(id 2) ─────────────────────────────│
  │      …                                          │
  │──── Goodbye(code 0, "shutting down") ─────────►│  agent stops: remove from registry, log "left"
  │──── close ────────────────────────────────────►│
```

### 3.2 Server: checking a `Hello`

The magic value comes first: if it's wrong, the server closes the connection without a `Status` (decided,
[PROTOCOL.md](PROTOCOL.md) 7.8). Then the server checks in this order and stops at the first failure (P13):

1. The frame type is `Hello` (state `AWAIT_HELLO`), otherwise `Status` 3.
2. The payload decodes, otherwise `Status` 2.
3. `version` is 1, otherwise `Status` 4.
4. `join_key` matches, otherwise `Status` 100. The comparison takes the same time whether the first byte or the last
   one differs (**constant-time comparison**, P14), so a key can't be guessed byte by byte by measuring response
   times. libsodium has `sodium_memcmp` for this from Phase 3; until then a short loop that compares every byte.
5. `name` follows the name rules (below), otherwise `Status` 103.
6. `name` isn't registered yet, otherwise `Status` 101.

The join key comes before the name checks on purpose. Someone without the key learns nothing, not even which names
are registered.

**Name rules** (P15): 1 to 255 bytes of valid UTF-8, no control characters, unique without regard to ASCII case
(hostnames aren't case-sensitive, and `desktop-abc1234` and `DESKTOP-ABC1234` are the same machine). The ban on
control characters also protects the logs: a name containing a line break could otherwise forge a log line. This
needs a new code, **103 `INVALID_AGENT_NAME`**.

Checking the name and adding it to the registry must be **one step** that no other connection can interleave with.
Otherwise two agents with the same name, connecting at the same moment, can both pass the check. With one thread
running the `io_context` this holds automatically; with several threads it needs a strand or a mutex.

### 3.3 Failure cases: agent side

| Case | Detected by | Handling | CLI shows (`tadft status`) | Label |
|---|---|---|---|---|
| DNS fails, connect refused, no route | connect error | `WAITING`, back off | not connected: can't reach the server | decided |
| Connect hangs | connect timeout 10 s | same | same | proposed (P16) |
| No answer to `Hello` | timeout 10 s | close, back off | not connected: server didn't answer | proposed (P16) |
| `Status` 4 (unsupported version) | answer | log once, retry at the longest backoff interval (the server may be updated) | not connected: server doesn't support this version | proposed (P18) |
| `Status` 100 (wrong join key) | answer | log once, retry at the longest backoff interval (the server's key may be changed back) | not connected: wrong join key, check the agent's config | proposed (P18) |
| `Status` 101 (name in use) | answer | back off and retry; gets in once the server drops the old entry | not connected: name already in use | decided (ARCHITECTURE.md) |
| `Status` 103 (invalid name) | answer | log, retry at the longest interval | not connected: the server rejected this machine's name | proposed (P15, P18) |
| Any other `Status` | answer | log, back off | not connected, with the code's message | proposed |
| `Welcome` with `version` ≠ 1 | check | protocol error: close, back off | not connected: protocol error | decided (P4) |
| `Welcome.ping_interval_s` outside 5–300 s | check | handle as malformed (P4) | not connected: protocol error | proposed (P19) |
| Connection lost while `REGISTERED` | end of stream, reset | back off (from the first step) | connecting | decided |
| No `PingAck` within one ping interval | timer | close, back off | connecting | proposed (P20) |
| `Goodbye` from the server (server stopping) | reader | close, back off; jitter spreads the reconnects of all agents | connecting | proposed (P21) |
| `Ping` from the server | reader | answer `PingAck` with the same id | — | decided (7.6) |

**Backoff** (P17): wait 1 s before the first retry, double after every failure, up to 60 s, with ±20 % random
**jitter**. Without jitter, every agent of a restarted server retries at exactly the same moments and they all hit
the server at once (a "thundering herd"). After a `Welcome`, the delay starts again at 1 s.

**Laptop sleep.** While a laptop sleeps, its agent sends no `Ping`. The server drops the agent after 3 intervals
(45 s at the default 15 s). After waking, the agent finds its `PingAck` missing and reconnects. If it wakes before
the server has dropped it, its new `Hello` gets `Status` 101, and the backoff retries until the old entry is gone, so
it is at most 3 intervals late.

**Clocks.** All timeouts and intervals use `std::chrono::steady_clock`, which never jumps. `system_clock` can jump
forwards or backwards (time synchronisation, the user changing the clock), which would fire timeouts too early or
never. `system_clock` is only for timestamps shown to people.

### 3.4 Failure cases: server side

| Case | Detected by | Handling | Code | Label |
|---|---|---|---|---|
| A connection never sends `Hello` | 10 s deadline | close (no `Status`: nothing has shown it speaks Tad-FT) | — | proposed (P12) |
| The connection doesn't start with `TADF` | magic check | close, log at debug level | — | decided (PROTOCOL.md 7.8) |
| First frame isn't `Hello` | state machine | `Status`, close | 3 | decided (P2) |
| `Hello` fails a check | 3.2 | `Status`, close (P11) | 2, 4, 100, 103, 101 | proposed (P13) |
| A second `Hello` on a registered connection | state machine | `Status`, close; the registry entry is removed | 3 | decided (P2) |
| Two agents with the same name connect at the same moment | registry | the first one wins, the second gets `Status` 101 | 101 | decided |
| Nothing received from a registered agent for 3 ping intervals | timer | close, remove, log "timed out" | — | decided (7.6) |
| `Goodbye` from an agent | reader | remove the entry **immediately**, log "left", so a restarted agent can register again at once | — | proposed (P22) |
| The server is shutting down | signal | `Goodbye` to every agent, close all connections | — | proposed (P21) |
| Many connections, or many wrong join keys from one address | — | Phase 7 (rate limits) | — | open |

### 3.5 What the server logs

| Event | Level | Contents |
|---|---|---|
| Connection accepted | debug | remote address |
| Registered | info | name, remote address |
| Rejected | warning | remote address, code, name (if valid) |
| Left (`Goodbye`) | info | name, code |
| Lost (end of stream or reset without `Goodbye`) | info | name |
| Timed out (no ping) | info | name, seconds since the last frame |
| Protocol error | warning | remote address or name, code, frame type |

The join key is **never** logged, not even a wrong one: a wrong key is often a correct key with a typo.

---

## 4. Phase 1: `tadft status` (CLI ↔ agent)

### 4.1 Finding and authenticating the agent

(P23) When the agent starts, it:

1. binds a TCP listener on `127.0.0.1`, port 0, so the operating system picks a free port. Binding to `127.0.0.1`,
   not `0.0.0.0`, is what keeps the endpoint local. The literal address matters: `localhost` can resolve to `::1`
   (IPv6) on macOS and Linux, and then the CLI and the agent would miss each other.
2. creates a random token (32 bytes, written as hex) at every start.
3. writes the port and the token to a file in its state directory, readable only by the user running the agent.
4. deletes the file when it exits cleanly.

The CLI reads that file, connects to the port and sends the token in `IpcHello`. Any program that can read the file
can control the agent, so the file's permissions are the security boundary, as with `tailscaled`'s socket. A proper
named pipe or Unix socket replaces this in Phase 7.

### 4.2 Normal flow

```
tadft                                         tadftd
  │ read port and token from the file           │
  │──── TCP connect 127.0.0.1:port ───────────►│  state AWAIT_IPC_HELLO, 5 s deadline
  │──── magic "TADF" ─────────────────────────►│  wrong bytes: close
  │──── IpcHello(id 1, version 1, token) ─────►│  check version, token
  │◄─── Status(id 1, OK) ──────────────────────│  state AUTHENTICATED
  │──── AgentInfoRequest(id 2) ───────────────►│  answer from memory at once
  │◄─── AgentInfoResponse(id 2, …) ────────────│
  │ print, close                                │
```

The agent answers `AgentInfoRequest` from its in-memory state **without waiting for the server connection** (P26).
While the agent is reconnecting, `tadft status` still answers at once, which is when the user needs it most.

### 4.3 Failure cases: CLI side

| Case | Detected by | CLI shows | Exit code | Label |
|---|---|---|---|---|
| No port/token file | file open | the agent isn't running (no file at `<path>`) | 2 | proposed (P23, P28) |
| File unreadable (permissions) | file open | can't read `<path>`: run `tadft` as the user that runs the agent | 2 | proposed |
| File malformed | parsing | the agent's file `<path>` is damaged; restart the agent | 2 | proposed |
| Connect refused (the file is stale: the agent crashed and didn't delete it) | connect error | the agent isn't running | 2 | decided (PHASE.md) |
| Another program now uses that port (stale file, port reused) | timeout, or the reply isn't a valid frame | the agent isn't responding | 2 | proposed. A reply that isn't Tad-FT usually fails the length check at once; a silent program needs the timeout |
| `Status` 102 (wrong token: the agent restarted between reading the file and connecting) | answer | the agent rejected the CLI; try again | 2 | proposed |
| `Status` 4 (the CLI was updated, the agent wasn't, or the other way round) | answer | the CLI and the agent are different versions; restart the agent | 2 | proposed |
| No answer within 10 s | timer | the agent isn't responding | 2 | proposed (P8) |
| Connection closed in the middle of the exchange | end of stream | the agent closed the connection unexpectedly | 2 | proposed |
| `AgentInfoResponse` malformed, or a reply of the wrong type | decoder | unexpected reply from the agent | 2 | proposed (P7) |

**Exit codes** (P28): 0 success; 1 the command was carried out and failed (refused by the agent, a peer or the
server); 2 the agent couldn't be reached or answered wrongly. CLI11 keeps its own codes for usage errors. Scripts can
then tell "the agent is down" from "the send was refused".

### 4.4 Failure cases: agent side (IPC)

| Case | Detected by | Handling | Code | Label |
|---|---|---|---|---|
| No `IpcHello` within 5 s | deadline | close | — | proposed (P24) |
| The connection doesn't start with `TADF` | magic check | close, log at debug level | — | decided (PROTOCOL.md 7.8) |
| First frame isn't `IpcHello` | state machine | `Status`, close | 3 | decided (P2) |
| Wrong token | constant-time comparison | `Status`, close, log a warning (never the token) | 102 | proposed (P14) |
| Unsupported version | check | `Status`, close | 4 | proposed |
| The CLI closes before reading the answer | write error | close quietly | — | decided |
| More than 16 CLI connections at once | counter | close new connections at once | — | proposed (P25) |
| Several requests on one connection | — | allowed, handled one at a time; the CLI uses one connection per command anyway | — | proposed (P25) |

### 4.5 What `tadft status` prints

| `state` | Last failure | Example output |
|---|---|---|
| 2 | — | `connected to vps.example.net:7000 as DESKTOP-ABC1234` |
| 1 | — | `connecting to vps.example.net:7000` |
| 0 | connect failed | `not connected: can't reach vps.example.net:7000 (retrying in 8 s)` |
| 0 | rejected, 100 | `not connected: wrong join key; check join_key in the agent's config` |
| 0 | rejected, 101 | `not connected: the name DESKTOP-ABC1234 is already in use (retrying)` |
| 0 | protocol error | `not connected: protocol error with the server (see the agent's log)` |

**Gap found: `AgentInfoResponse` can't express all of these yet.** Its `last_reject_code` is a `Status` code, but
"connect refused", "timed out" and "connection lost" aren't answers from the server and have no code. Proposal (P27):
add a field `u8 last_failure` before `last_reject_code`:

| Value | Meaning | `last_reject_code` |
|---|---|---|
| 0 | none | 0 |
| 1 | connect failed | 0 |
| 2 | timed out (connect, `Hello` or ping) | 0 |
| 3 | rejected by the server | the `Status` code |
| 4 | protocol error | the code of the error |
| 5 | connection lost | 0 |

A `u16 retry_in_s` (seconds until the next attempt) would also let the CLI print "retrying in 8 s". It's optional.

---

## 5. Phase 2: `tadft peers`

### 5.1 Normal flow

```
tadft                       tadftd                                tadft-server
  │── IpcHello, Status OK ──►│                                       │
  │── PeersRequest(id 2) ───►│── PeerListRequest(id 7) ─────────────►│  read the registry
  │                          │◄── PeerListResponse(id 7, list) ──────│
  │◄── PeersResponse(id 2) ──│  same list                            │
  │ print, close             │                                       │
```

The agent keeps a table that maps its request to the server (id 7) to the waiting CLI connection and its request
(id 2). The two ids are unrelated: each belongs to its own connection.

### 5.2 Messages (proposed, P29)

| Type | Name | Direction | Payload |
|---|---|---|---|
| `0x20` | `PeerListRequest` | agent → server | empty |
| `0x21` | `PeerListResponse` | server → agent | `u32 count`, then `count` times: `string name`, `u64 connected_for_s` |
| `0x84` | `PeersRequest` | CLI → agent | empty |
| `0x85` | `PeersResponse` | agent → CLI | same as `PeerListResponse` |

- **`connected_for_s` rather than a timestamp.** "Connected since 14:02" from the server's clock, compared with the
  CLI's clock, shows nonsense when the two clocks differ (clock skew). A duration measured by the server alone
  doesn't depend on anyone's clock.
- **The list includes the agent itself.** The CLI marks it `(this machine)`. That's simpler for the server, and
  shows the user what name the others see.
- **Size.** The largest entry is 4 + 255 + 8 = 267 bytes, so even with the longest names a 1 MiB payload holds
  about 3,900 peers, far more than a personal server needs. No paging needed.

### 5.3 Failure cases

The CLI side has all the cases of 4.3 (the agent not running, wrong token, …). Specific to `peers`:

| Case | Detected by | Handling | Code | CLI shows | Label |
|---|---|---|---|---|---|
| The agent isn't registered (`state` 0 or 1) | agent | answer at once, without asking the server | 104 | the agent isn't connected to the server: `<last failure>` | proposed (P31) |
| The server doesn't answer within 5 s | agent's timer | answer the CLI | 7 | the server didn't answer | proposed (P8, P31) |
| The server connection drops while the request is pending | agent | answer the CLI; reconnect as usual | 104 | the agent lost its connection to the server | proposed (P31) |
| `PeerListResponse` malformed | agent's decoder | `Status` 2 to the server, close the server connection, reconnect; answer the CLI | 6 | the server sent an invalid reply | decided (P4) |
| `count` larger than the payload can hold | decoder, **before** allocating | malformed (see below) | 2 | — | proposed (P30) |
| The CLI closes before the answer arrives | write error, or the CLI connection is gone | drop the server's late answer | — | — | proposed (P6, P32) |
| Two `tadft peers` at the same time | — | two server requests with different ids, each answer goes to its own CLI | — | — | decided |
| `PeerListRequest` before `Welcome` | server's state machine | `Status`, close | 3 | — | decided (P2) |
| An agent joins or leaves just after the answer | — | none: the list is a snapshot | — | — | decided |

**Never trust a count from the wire.** A decoder that calls `peers.reserve(count)` with `count` = 4,294,967,295 asks
for hundreds of gigabytes and dies with `std::bad_alloc`, from one small hostile frame. Check first that `count`
entries could fit at all: each entry needs at least 12 bytes (an empty name's 4-byte length and the 8-byte
duration), so `count` × 12 must not exceed the bytes remaining (P30). Then decode entry by entry; each one still
checks its own lengths.

**New codes** (P31): **7 `TIMEOUT`**: a request the receiver made on the sender's behalf timed out. **104
`NOT_REGISTERED`**: the agent can't forward the request because it isn't registered with the server.

---

## 6. Phase 3 outline: `tadft send` and `tadft get`

To be turned into full tables when Phase 3 starts. Every agent-to-agent message travels in a relay envelope
([PROTOCOL.md](PROTOCOL.md) 7.4).

**Errors inside an envelope** (P33, decided 2026-12-24). The closing rules of 2.1 are for a connection's own frames. If B
closed its server connection because A sent it a bad inner frame, A could knock B offline whenever it liked. B
drops the inner frame and answers A with a `Status` through the relay instead. It never answers a bad `Status`.

### 6.1 `tadft send <peer> <file>`

```
tadft A        tadftd A                    tadft-server                   tadftd B
  │ send ──────►│── RelayTo(B, Offer) ───────►│── RelayFrom(A, Offer) ───────►│ checks name, space
  │             │◄── RelayFrom(B, Accept) ────│◄── RelayTo(A, Accept) ────────│ opens a temp file
  │             │── RelayTo(B, Chunk) … ─────►│── RelayFrom(A, Chunk) … ─────►│ writes
  │◄─ progress ─│                             │                               │
  │             │◄── RelayFrom(B, Complete) ──│◄── RelayTo(A, Complete) ──────│ hash ok, rename
  │◄─ done ─────│                             │                               │
```

Cases to work out:

- **Before anything is sent (CLI and A)**: the file doesn't exist, is a directory, can't be read; size 0 (allowed?);
  the peer is A itself; the peer name differs only in case.
- **Offer**: the peer isn't connected (`Status` 200 from the server); B refuses (`Status` 303 invalid name, 304 no
  space); a name clash in the inbox (ARCHITECTURE.md open question 2).
- **The peer disappears after the offer, before it answers.** The server doesn't track transfers (it never reads
  inner frames), so it can't tell A. Options: A's timeout, or the server tells every agent when an agent leaves (a
  peer-left event in `0x20–0x3F`). Open.
- **During the chunks**: A's or B's server connection drops, or the server restarts. Phase 3 fails the transfer
  (each side detects it through its own connection, or through a timeout of inactivity); Phase 4 resumes it. B's
  disk fills up (`TransferFailed` from B). A file that changes while it's being sent (compare size and modification
  time before and after; the hash catches the rest).
- **At the end**: the hash doesn't match: B deletes the temp file and sends `TransferFailed`; A's CLI reports it.
- **The CLI is killed during a send.** Does the transfer continue in the agent, which owns it, and `tadft transfers`
  shows it later (like Taildrop)? Or does it stop? Open; the first fits the agent/CLI split.
- **An agent is killed**: B is left with a temp file. Delete it at the next start (Phase 3), or keep it for resume
  (Phase 4).
- **Order of chunks**: TCP keeps them in order on A → server and on server → B. They stay in order end to end only
  if the server forwards everything from A to B through **one queue per destination, in arrival order**. Make that a
  server rule.
- **Slow B**: backpressure (PHASE.md Phase 3) instead of the 4 MiB limit of P9; the server must never buffer a whole
  file.
- **Size**: a `Chunk` frame, its envelope and (from Phase 5) the encryption overhead must fit in 1 MiB.
- **Unknown transfer id** in a `Chunk` or `Complete` (a late message from a cancelled transfer): drop, or answer
  `Status`? Open.
- **Several transfers at once**: ARCHITECTURE.md open question 1.

### 6.2 `tadft get <peer> <path>`

```
tadft A        tadftd A                    tadft-server                   tadftd B
  │ get ───────►│── RelayTo(B, GetRequest) ──►│── RelayFrom(A, GetRequest) ──►│ path inside shared folder?
  │             │◄── RelayFrom(B, Offer) ─────│◄── RelayTo(A, Offer) ─────────│ yes: the send flow, B → A
  │             │      … 6.1 with B as sender …                               │
```

Cases to work out:

- **B refuses**: `Status` 300 not found, 301 outside the shared folder, 302 no shared folder. B logs every request
  (decided, PHASE.md).
- **The path is a directory**, or a symlink inside the folder that points outside (301, decided).
- **B is slow to start** (a large file to hash before it can offer): A's timeout for the `get` must allow for that, or
  B answers with a "working on it" first. Open.
- **Matching**: the `Offer` carries the `GetRequest`'s request id (decided). An `Offer` that matches no pending `get`
  is a normal send, accepted automatically.
- **The requester's CLI is gone** by the time the file comes: same question as a killed CLI in 6.1.
- **The same file requested twice** at the same time: two separate transfers, or the second one joins the first?
  Open.

### 6.3 Listing a peer's shared files

Decided 2026-12-24: a peer's status includes the files in its shared folder. The command, the messages and the flow
are open ([ARCHITECTURE.md](ARCHITECTURE.md), open question 5). Cases to work out: the peer isn't connected; it has
no shared folder, or an empty one; the list doesn't fit in one frame; a symlink points out of the folder (don't list
what `get` would refuse); a listed file is gone by the time it's requested.

---

## 7. Phase 4 outline: resume, `tadft transfers`, `tadft cancel`

Cases to work out:

- **Who restarts a transfer after a reconnect.** Proposal for later: the sender offers again with the **same
  transfer id**; the receiver answers with the chunks it already has (a bitmap); the sender sends only the rest.
- **The receiver restarted**: its bitmap file is missing or damaged, so it starts over.
- **The file changed on the sender since the first offer**: the manifest or the whole-file hash differs, so the
  transfer starts over.
- **A chunk arrives twice** after a resume (question 4 of the method). Writing a chunk at its own offset, then
  checking its hash, makes this harmless.
- **Giving up**: after a configurable time without progress, delete the state and report the transfer as failed.
- **`tadft cancel <id>`** on either side: tell the peer through the relay. If the peer is offline, cancel locally;
  the peer finds out when its resume attempt hits an unknown transfer id.
- **`tadft transfers`**: answered from the agent's local state; it needs no network.
- **Both sides offline at different times**: who keeps the state longer, and is the give-up time counted from the
  last progress or from the start?

---

## 8. Decisions to make

Accept, change or reject each one. ✅ marks the ones decided on 2026-12-24. Accepted proposals then move into [PROTOCOL.md](PROTOCOL.md) (the wire-format
ones) or stay here as decided behaviour.

### Shared rules

| # | Proposal | Section |
|---|---|---|
| P1 ✅ | `length` above 1 MiB: `Status` 5 (best effort), then close | 2.1 |
| P2 ✅ | Type not accepted on the connection or in its current state: `Status` 3, then close | 2.1, 2.4 |
| P3 ✅ | Type undefined but inside an accepted range: `Status` 1, then close (changed: the proposal was to continue) | 2.1 |
| P4 ✅ | Payload doesn't decode, or has bytes left over: `Status` 2, then close | 2.1 |
| P5 ✅ | Once a frame has started, it must be complete within 30 s, otherwise close | 2.1 |
| P6 | A response with no pending request is dropped and never answered | 2.2 |
| P7 | A response of the wrong type for its request counts as malformed | 2.2 |
| P8 | Request timeouts: `Hello` 10 s, other agent → server requests 5 s, CLI → agent 10 s | 2.2 |
| P9 ✅ | More than 4 MiB queued for sending on one connection: close (until Phase 3's backpressure) | 2.3 |
| P10 | `Goodbye.code` uses the `Status` code table; 0 = normal | 2.3 |
| P11 ✅ | Close gracefully: last frame, `shutdown`, read and discard for up to 2 s, then close | 2.3 |
| P34 ✅ | P5 and P9 close at once, without the graceful part; otherwise the 2 s of P11 also cover sending the last frame | 2.3 |

### Registration

| # | Proposal | Section |
|---|---|---|
| P12 | A connection without `Hello` within 10 s is closed without a `Status` | 3.4 |
| P13 | `Hello` checks in the order type, payload, version, join key, name rules, name free | 3.2 |
| P14 | Join key and IPC token are compared in constant time | 3.2, 4.4 |
| P15 | Agent names: 1–255 bytes of UTF-8, no control characters, unique ignoring ASCII case; new code 103 `INVALID_AGENT_NAME` | 3.2 |
| P16 | Agent: connect timeout 10 s, `Welcome` timeout 10 s | 3.3 |
| P17 | Backoff from 1 s, doubling to 60 s, ±20 % jitter, back to 1 s after a `Welcome` | 3.3 |
| P18 | After `Status` 4, 100 or 103, keep retrying at 60 s and log once | 3.3 |
| P19 | `ping_interval_s` must be 5–300 s; the server's default is 15 s | 3.3 |
| P20 | One `Ping` outstanding at a time; no `PingAck` within one interval: reconnect | 3.3 |
| P21 | A stopping server sends `Goodbye` to every agent; agents reconnect with the normal backoff | 3.3, 3.4 |
| P22 | A `Goodbye` from an agent removes its registry entry immediately | 3.4 |

### CLI ↔ agent

| # | Proposal | Section |
|---|---|---|
| P23 | IPC on `127.0.0.1`, port picked by the OS; port and a fresh 32-byte token in a file only the user can read, deleted on clean exit | 4.1 |
| P24 | A CLI connection without `IpcHello` within 5 s is closed | 4.4 |
| P25 | At most 16 CLI connections at once; several requests per connection, one at a time | 4.4 |
| P26 | The agent answers the CLI from memory and never waits on the server connection, except to forward a request (with its own timeout) | 4.2 |
| P27 | `AgentInfoResponse` gets `u8 last_failure` (0 none … 5 connection lost); optionally `u16 retry_in_s` | 4.5 |
| P28 | CLI exit codes: 0 success, 1 refused or failed, 2 agent unreachable or answered wrongly | 4.3 |

### Phase 2

| # | Proposal | Section |
|---|---|---|
| P29 | `PeerListResponse`/`PeersResponse`: `u32 count`, then `string name`, `u64 connected_for_s` per peer; the agent itself included | 5.2 |
| P30 | A decoder checks that `count` entries can fit in the remaining bytes before allocating anything | 5.3 |
| P31 | New codes 7 `TIMEOUT` and 104 `NOT_REGISTERED` | 5.3 |
| P32 | A server answer that arrives after its CLI has gone is dropped | 5.3 |

### Phase 3

| # | Proposal | Section |
|---|---|---|
| P33 ✅ | An error in a frame inside a relay envelope never closes the receiver's server connection: drop the frame, answer the sender with a `Status` through the relay | 6 |

### Already open elsewhere, and needed by these flows

- **Listing a peer's shared files** ([ARCHITECTURE.md](ARCHITECTURE.md), open question 5).
