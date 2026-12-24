# Tad-FT — Architecture

What each program does, what it stores, and how the programs talk to each other. The staged plan is in
[PHASE.md](../PHASE.md); the networking background is in [NETWORKING.md](../base/NETWORKING.md). Message names below are
illustrative: the real ones are decided when each phase needs them.

## Overview

Tad-FT sends a file from one machine to another, like `scp` or Tailscale's Taildrop: the sender picks a peer and a
file, and the file arrives in the peer's inbox folder. Nothing is published or announced in advance (**push
model**). Like `scp`, it also works the other way: `tadft get <peer> <path>` asks a peer for a file from its
**shared folder**, and the peer sends it back with an ordinary send.

Each user **self-hosts** their own server, much like a Tailscale network: the server and the agents registered on
it form one trust domain. Every agent on the server is trusted, so a received file is accepted automatically, as
with `scp`.

Most clients are behind CGNAT, so no client can accept incoming connections. Every agent therefore keeps **one
outgoing connection to a public server**, and everything between agents travels through the server (**relay**).

```
     machine A                     public host                    machine B
tadft ──IPC──► tadftd ═══TCP═══► tadft-server ◄═══TCP═══ tadftd ◄──IPC── tadft

═══  opened by the agent, kept open; the server never opens a connection
──►  local only, one connection per CLI command
```

## Components

### `tadft-server` — registry and relay

|                         |                                                                                                                             |
| ----------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| **Role**          | Knows which agents are connected, forwards messages and file data between them, and decides who belongs to the trust domain |
| **Stores**        | In memory only: connected agents (name, connection, connected since, last heartbeat; public key from Phase 5)               |
| **Talks to**      | Agents only, over the connections they open                                                                                 |
| **Controlled by** | Config file and command-line options (port, join key); observed through logs. No admin CLI (decision)                       |
| **Never does**    | Store files, connect to an agent, read file contents (encrypted end to end from Phase 5)                                    |

Responsibilities:

- Accept agent connections and register them; drop them on disconnect or missed heartbeats.
- Answer requests about the registry, such as the peer list.
- Forward any message addressed to another agent. The server **stamps the sender's identity** on it, so an agent
  can't pretend to be someone else, and replies with an error if the target isn't connected.
- Protect itself: frame size limits, backpressure on slow receivers, later rate limits.

If the server restarts, its registry is empty until the agents reconnect, which they do by themselves.

### `tadftd` — the agent

|                      |                                                                                                                                                  |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| **Role**       | Long-running process on each client machine. Does all the real work for the CLI                                                                  |
| **Stores**     | Config (server address, join key, inbox folder, shared folder); transfer state (persisted from Phase 4); identity keypair and the server's public key (Phase 5) |
| **Talks to**   | The server (one connection it keeps open) and the local CLI (local IPC)                                                                          |
| **Never does** | Accept connections from the network; the IPC endpoint is local only                                                                              |

Responsibilities:

- Register under the machine's hostname (e.g. `DESKTOP-ABC1234`).
- Keep the server connection alive: send heartbeats, reconnect with backoff after a failure.
- **Sending**: offer the file to the target agent, stream it in chunks once accepted, report progress to the CLI.
- **Receiving**: accept the offer automatically, write to a temporary file, verify the hash, move the file into the
  inbox. Reject only what can't be stored (invalid name, not enough disk space).
- **Serving a get**: check that the requested path lies inside the shared folder, then send the file to the
  requester as an ordinary send. Everything outside the shared folder is refused, even though the requester is
  trusted.
- Resume interrupted transfers in both roles (Phase 4).

### `tadft` — the CLI

|                    |                                                                                       |
| ------------------ | ------------------------------------------------------------------------------------- |
| **Role**     | Short-lived command: parses arguments, asks the local agent, prints the answer, exits |
| **Stores**   | Nothing                                                                               |
| **Talks to** | The local agent only. Never the server                                                |

Planned commands: `status` (Phase 1), `peers` (2), `send <peer> <file>` and `get <peer> <path>` (3), `transfers`
and `cancel` (4). There is no `trust` command: being registered on the server is what makes a peer trusted. If the
agent isn't running, the CLI says so clearly.

## Connections

| Connection           | Opened by | Lifetime                  | Carries                                                         | From phase                                     |
| -------------------- | --------- | ------------------------- | --------------------------------------------------------------- | ---------------------------------------------- |
| CLI ↔ agent         | CLI       | One command               | Requests, responses, progress                                   | 1 (loopback TCP), 7 (named pipe / Unix socket) |
| Agent ↔ server, TCP | Agent     | As long as the agent runs | Registration, heartbeats, requests, relayed messages, file data | 1                                              |
| Agent ↔ server, UDP | Agent     | During transfers          | File data through `tad::transport`                            | 6                                              |

All three use the same framing and message encoding from `tad::protocol`.

## Main flows

### Registration (Phase 1)

```
tadftd A                            tadft-server
   │──── connect ──────────────────────►│
   │──── Hello("DESKTOP-ABC1234") ─────►│  add to registry
   │◄─── Welcome(ping interval) ────────│
   │──── Ping (every N s) ─────────────►│  nothing for 3 intervals → remove
   │◄─── PingAck ───────────────────────│  no PingAck in time → agent reconnects
```

### Sending a file (Phases 3–4)

```
tadft A        tadftd A                tadft-server               tadftd B
  │ send B f.txt  │                         │                         │
  │──────────────►│── Offer(to=B) ─────────►│                         │
  │               │                         │── Offer(from=A) ───────►│  accepts automatically
  │               │                         │◄── Accept ──────────────│
  │               │◄── Accept(from=B) ──────│                         │
  │               │── Chunk 0 … n ─────────►│── Chunk 0 … n ─────────►│  write temp file
  │◄── progress ──│                         │                         │
  │               │                         │◄── Complete ────────────│  verify hash, move into inbox
  │◄── done ──────│◄── Complete ────────────│                         │
```

`Offer` carries the file name, size and whole-file hash. Every agent-to-agent message in these diagrams travels
inside a relay envelope: A sends `RelayTo(peer=B, frame)`, and the server forwards `RelayFrom(peer=A, frame)`, filling
in the sender itself (see [PROTOCOL.md](PROTOCOL.md) 7.4).

In Phase 4, if the connection drops, B keeps a record of the chunks it has; after reconnecting, A sends only the
missing ones. From Phase 5, the offer and the chunks are encrypted between A and B, so the server only sees the
routing fields.

### Getting a file (Phase 3)

```
tadft A          tadftd A                tadft-server               tadftd B
  │ get B a.pdf     │                         │                         │
  │────────────────►│── GetRequest(to=B) ────►│── GetRequest(from=A) ──►│  path inside shared folder?
  │                 │                         │                         │  yes: send a.pdf to A
  │                 │◄── Offer(from=B) ───────│◄── Offer(to=A) ─────────│  carries the request id
  │                 │  … from here on, the "Sending a file" flow with B as sender …     │
  │◄── done ────────│                         │                         │
```

If the path is outside the shared folder or doesn't exist, B answers a `Status` with the reason's code instead, and
A's CLI prints it. The server forwards both messages like any other agent-to-agent message, so it needs no new code.

## Where the code lives

| Program          | Its own code (`apps/`)                                              | Libraries it uses                 |
| ---------------- | --------------------------------------------------------------------- | --------------------------------- |
| `tadft-server` | Registry, routing, server config                                      | `net`, `protocol`, `crypto` |
| `tadftd`       | Connection manager, transfer coordination, IPC endpoint, agent config | all six                           |
| `tadft`        | Argument parsing (CLI11), output formatting                           | `net`, `protocol`             |

The libraries and their rules are listed in [PHASE.md](../PHASE.md) ("Internal libraries"). Shared logic goes into a
library; anything only one program needs stays in that program.

## Compared with the course assignment

Tad-FT keeps the assignment's split into a long-running program plus a small CLI that talks to it locally. These
parts change:

| Assignment                                      | Tad-FT                                           | Why                                               |
| ----------------------------------------------- | ------------------------------------------------ | ------------------------------------------------- |
| Publish files, then others fetch them by name   | Send to a peer, or get a path from its shared folder | Decision: push model, plus scp-style get      |
| Server connects to a client (for `ping`)      | Only agents open connections                     | Clients behind CGNAT can't accept connections     |
| A new TCP connection per command                | One long-lived connection with heartbeats        | Same reason; also shows who is online             |
| Peers transfer files directly                   | Files go through the server                      | Same reason                                       |
| Server has its own CLI (`discover`, `ping`) | Config file and logs only                        | Decision                                          |
| Messages are text split on `*`                | Binary, length-prefixed frames                   | Names may contain any character; files are binary |
| Hosts identified by IP address                  | Agents identified by name, then by key (Phase 5) | Addresses change behind NAT                       |

## Decisions

- **Agent names (2026-12-18):** an agent registers under the machine's hostname, e.g. `DESKTOP-ABC1234`.
- **Trust and accepting files (2026-12-18):** each user self-hosts a server. Every agent registered on it is
  trusted, so a received file is accepted automatically, as with `scp`. There is no per-peer trust command. The
  server is the trust authority, which makes **controlling who may register** the security boundary.
- **Join key (2026-12-18):** the server's config holds a join key. Every agent has it in its own config and sends it
  in `Hello`; the server rejects a `Hello` with a wrong or missing key. Until Phase 5 encrypts the server
  connection, the key travels in plain text, so anyone who can watch the traffic can learn it: acceptable during
  development, not for a server on the internet. Phase 5 can tie membership to each agent's identity key.
- **Duplicate names (2026-12-18):** the server rejects a `Hello` whose name is already registered, with an error
  the CLI can show (`tadft status`: "name already in use"). One side effect: an agent that reconnects before the
  server has noticed its old connection is gone is also rejected. Its reconnect backoff keeps retrying, and it gets
  in once the heartbeat timeout removes the old entry. From Phase 5, the same identity key can mean "same machine,
  replace the old connection".
- **Getting files (2026-12-21):** `tadft get <peer> <path>` asks a peer for a file, like `scp peer:path .`. The peer
  serves files only from **one shared folder** in its config, separate from its inbox. Nothing is published or
  indexed on the server. Trust in the requester
  doesn't widen the scope: one compromised machine should not be able to read every file on the others.
- **Listing shared files (2026-12-24):** a peer's status includes the files in its shared folder. This replaces the
  part of the 2026-12-21 decision that ruled out browsing. Only the shared folder is visible, never the inbox or
  anything else. `Ping` stays empty, so the list doesn't travel with the heartbeat.

## Open questions

To decide in the phase listed.

1. **Several transfers at once (Phase 3).** Probably yes, identified by transfer id. Do they share bandwidth
   fairly, or run one after another?
2. **Name clashes in the inbox (Phase 3).** Rename the new file (`report (1).pdf`) or refuse it?
3. **No shared folder configured (Phase 3).** Turn `get` off for that agent (every request gets "no shared folder"),
   or use a default folder such as `~/TadFT/Shared`? Turning it off is the safer default.
4. **Where a fetched file lands (Phase 3).** Always the inbox, or an optional local destination
   (`tadft get <peer> <path> [dest]`)?
5. **How shared files are listed (Phase 3).** Suggestion: ask the peer when the user asks, through the relay, with a
   command for one peer. The list is then always current, and the server can't read it once Phase 5 encrypts
   agent-to-agent messages. It needs the relay envelope, hence Phase 3 rather than Phase 2. Also to decide: one
   folder level at a time or everything at once, which details per file, and what to do with a list above 1 MiB.
