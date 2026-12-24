# Networking reference for Tad-FT

A refresher on the networking behind this project, ending with how a file actually crosses the wire.
Sections 1–5 are general theory, each tied back to Tad-FT. Section 6 puts them together for one file.

Packet layouts and sizes here are **illustrative**: they make the arithmetic concrete, but the real formats
get decided in Phases 1, 5 and 6. Undecided points are collected in [section 7](#7-open-design-decisions).

1. [The 7 layers](#1-the-7-layers)
2. [IP, UDP and TCP](#2-ip-udp-and-tcp)
3. [Packets and data recovery](#3-packets-and-data-recovery)
4. [Bitwise operations](#4-bitwise-operations)
5. [Network cryptography](#5-network-cryptography)
6. [How Tad-FT sends a file](#6-how-tad-ft-sends-a-file)
7. [Open design decisions](#7-open-design-decisions)

---

## 1. The 7 layers

| # | OSI layer    | Job                             | Unit               | Examples                | In Tad-FT                                          |
| - | ------------ | ------------------------------- | ------------------ | ----------------------- | -------------------------------------------------- |
| 7 | Application  | Meaning of the data             | Message            | HTTP, DNS, SSH          | `tad::protocol`, `tad::transfer`               |
| 6 | Presentation | Encoding, encryption            | –                 | UTF-8, TLS (roughly)    | encoding in `tad::protocol`; `tad::crypto`     |
| 5 | Session      | Long-lived conversations        | –                 | login state, resumption | registration, transfer id, resume state            |
| 4 | Transport    | Process to process; reliability | Segment / datagram | TCP, UDP                | OS TCP; **`tad::transport` on top of UDP** |
| 3 | Network      | Host to host across networks    | Packet             | IP, ICMP                | OS                                                 |
| 2 | Data link    | One hop on a local link         | Frame              | Ethernet, Wi-Fi         | OS / hardware                                      |
| 1 | Physical     | Bits on a medium                | Bit                | copper, fibre, radio    | hardware                                           |

Real systems follow the simpler TCP/IP model, which merges 5–7 into "application" and 1–2 into "link". OSI
is mostly useful as vocabulary ("a layer 4 load balancer").

**Encapsulation.** Each layer treats everything from the layer above as opaque payload and adds its own
header:

```
[ Ethernet 14 | IPv4 20 | UDP 8 | Tad-FT transport header | encrypted file bytes ]
   layer 2      layer 3   layer 4   our own layer 4 part     layers 5-7
```

The library split in [PHASE.md](../PHASE.md) follows the same idea. `tad::transport` moves bytes without knowing
they are a file, and `tad::transfer` handles chunks without knowing whether TCP or UDP carries them.

---

## 2. IP, UDP and TCP

### IP: best effort, host to host

IP delivers a packet to an address, and promises nothing else. A packet may be **lost, duplicated, reordered,
delayed or (rarely) corrupted**. Everything in section 3 exists because of that sentence.

Header fields worth knowing: source/destination address, protocol number (TCP = 6, UDP = 17), TTL (dropped
at 0, which prevents routing loops), and the fragmentation fields.

|                  | IPv4                                | IPv6            |
| ---------------- | ----------------------------------- | --------------- |
| Address          | 32-bit                              | 128-bit         |
| Header           | 20 bytes minimum                    | 40 bytes, fixed |
| Fragmentation    | Routers may do it, unless DF is set | Only the sender |
| Minimum link MTU | 68 (1500 is typical)                | 1280            |

**Ports** are a layer 4 concept. IP finds the machine and the port finds the socket. A connection is identified
by `(protocol, source IP, source port, destination IP, destination port)`.

**NAT and CGNAT.** A NAT rewrites private `address:port` pairs to public ones and remembers the mapping so that
replies can return. The mapping is created by *outgoing* traffic, so an outside host can't start a conversation.
With CGNAT the ISP runs another NAT that you can't configure. The consequences for Tad-FT:

- Agents always connect *out* to the server. The server never dials an agent.
- A UDP mapping may expire after about 30 s of silence, so idle agents must send keepalives.
- The public port can change mid-session, so a session is identified by an id in the packet, not by the
  source address (Phase 6).

### UDP vs TCP

|                             | UDP                           | TCP                                               |
| --------------------------- | ----------------------------- | ------------------------------------------------- |
| Abstraction                 | Separate **datagrams**  | Continuous **byte stream**                  |
| Message boundaries          | Kept: one send is one receive | **Not kept**                                |
| Setup                       | None                          | 1 round trip                                      |
| Delivery, order, duplicates | No guarantees                 | Reliable, in order, no duplicates                 |
| Flow and congestion control | None; it's your job           | Built in                                          |
| Header                      | 8 bytes                       | 20–60 bytes                                      |
| One lost packet             | Affects that datagram only    | Holds back all later data (head-of-line blocking) |

TCP having no message boundaries is the classic bug source. Two 100-byte sends may arrive as one 200-byte read,
or as 37 and then 163. That is why Phase 1 has **length-prefixed framing**:

```
[ length: u32 ][ message: length bytes ][ length: u32 ][ message ... ]
```

The reader buffers until it has 4 bytes, decodes the length, **rejects it if it exceeds the maximum frame
size**, then waits for that many bytes. Without the limit, a hostile peer can claim 4 GiB and make you
allocate it.

### TCP handshake and close

```
Client                                  Server
  │── SYN        seq=x ──────────────────►│   "I want to talk; my bytes start at x"
  │◄── SYN+ACK   seq=y, ack=x+1 ──────────│   "OK; mine start at y, I got your x"
  │── ACK        ack=y+1 ────────────────►│   "I got your y"          (may carry data)
```

It takes three messages because **each side must announce its starting sequence number and have it
acknowledged**. The middle message does two of those jobs. Starting numbers are unpredictable, so that stale
packets or an attacker can't easily slip data into a connection.

Close works per direction: each side sends FIN and gets an ACK. The side that closes first stays in
`TIME_WAIT` for a while to absorb late packets. This is why a restarted server may fail with "address already
in use", and why servers on Linux and macOS set `SO_REUSEADDR` (on Windows that option means something
different and less safe).

TCP doesn't notice a peer that silently vanishes (power loss, expired NAT mapping) while the connection is
idle. Hence the application-level **heartbeats** in Phase 1.

### A handshake over UDP

UDP has no connections, so `tad::transport` must create its own. Two concerns that TCP users rarely see:

- **Combine it with the crypto handshake.** QUIC and WireGuard do transport setup and key exchange in the same
  round trip.
- **Source addresses can be forged.** If the server answers a small unauthenticated packet with a large one, an
  attacker can aim it at a victim (an amplification attack). Until an address is validated, reply with little or
  nothing. QUIC limits replies to 3× the bytes received.

---

## 3. Packets and data recovery

### Packet size: MTU

The MTU is the largest IP packet a link carries, usually 1500 bytes. Tunnels, PPPoE and mobile networks reduce
it.

```
1500 - 20 (IPv4) - 8 (UDP) = 1472 bytes of UDP payload
1500 - 40 (IPv6) - 8 (UDP) = 1452
1280 - 40 (IPv6) - 8 (UDP) = 1232   at IPv6's minimum MTU
                             ~1200   safe choice almost everywhere (QUIC uses it too)
```

A larger UDP datagram is *fragmented* by IP. If **any** fragment is lost, the whole datagram is lost. A maximum
size datagram of about 64 KiB becomes 45 fragments, so at 1% loss it arrives only 0.99⁴⁵ ≈ 64% of the time.
Some networks also drop fragments entirely. So do the splitting yourself and send about 1200 bytes at a time.

### Detecting errors

| Tool                         | Detects                                   | Used by                      |
| ---------------------------- | ----------------------------------------- | ---------------------------- |
| 16-bit checksum              | Most random bit errors; weak              | IP header, TCP, UDP          |
| CRC-32                       | Random errors, much better                | Ethernet, zip                |
| Cryptographic hash (BLAKE2b) | Any change, if the hash itself is trusted | Tad-FT chunks and whole file |
| MAC / AEAD tag               | Any change, including deliberate ones     | Tad-FT encryption            |

A corrupted UDP datagram normally fails its checksum and gets dropped by the OS, so corruption mostly looks like
loss.

### Reliability: the parts you will build in Phase 6

**Sequence numbers** let the receiver order data, spot gaps and ignore duplicates.

**ACKs** tell the sender what arrived. A *cumulative* ACK means "I have everything up to N". A **selective ACK
(SACK)** adds ranges, so the sender resends only the gaps:

```
Sent:      1  2  3  4  5  6  7  8
Received:  1  2  3  .  5  6  .  8
Cumulative ACK: 3             sender can't tell whether 5, 6 and 8 arrived
With SACK:      3 + {5-6, 8}  sender resends only 4 and 7
```

**Loss detection** has two triggers, and you need both:

1. *Later packets were acknowledged.* If packets 5, 6 and 7 are ACKed and 4 isn't, 4 is probably lost. The usual
   threshold is three later packets, which tolerates mild reordering. This reacts in about 1 RTT.
2. *Timeout (RTO).* Needed when the last packets of a burst are lost, since nothing follows them.

**The timeout** comes from measured RTT (RFC 6298):

```
RTTVAR = 3/4 · RTTVAR + 1/4 · |SRTT − sample|     how much RTT varies (updated first)
SRTT   = 7/8 · SRTT   + 1/8 · sample              smoothed RTT
RTO    = SRTT + 4 · RTTVAR                        doubled after each consecutive timeout
```

Too short causes needless resends; too long leaves the connection stalled. Doubling keeps you from hammering a
network that is already struggling.

**Retransmission ambiguity.** If packet 4 is sent twice and then ACKed, which copy was that? You can't measure RTT
from it. TCP discards such samples (Karn's algorithm). QUIC's cleaner answer, and a good one to copy: **never reuse
a packet number**. Use two separate numbers:

- **packet number**: identifies one transmission, always increases; used for ACKs, RTT and loss
- **stream offset**: where the bytes belong; used for reassembly

Resent data gets a new packet number and keeps its stream offset.

### Going fast: windows

Sending one packet and waiting for its ACK gives one packet per round trip. At 80 ms RTT that's about 14.5 KB/s.
Instead, keep many packets **in flight**. The amount needed to fill a link is the **bandwidth-delay product**:

```
BDP = bandwidth × RTT = 100 Mbit/s × 80 ms = 1 MB ≈ 830 packets of 1200 bytes in flight
```

Two separate limits decide how much you may have in flight, and the smaller one wins:

|                                                  | Protects               | Who decides                         |
| ------------------------------------------------ | ---------------------- | ----------------------------------- |
| **Flow control** (receive window)          | The receiver's memory  | Receiver advertises free space      |
| **Congestion control** (congestion window) | The network in between | Sender infers it from loss or delay |

**AIMD**, the classic congestion control, adds about 1 packet per RTT while all is well and halves the window on
loss. **Slow start** comes first and doubles the window each RTT until the first loss or a threshold. Also
**pace** packets across the RTT: a burst of 800 packets overflows router queues and causes the loss you were
trying to avoid.

### Three kinds of recovery

|                                    | Handles                | Costs                     | Tad-FT             |
| ---------------------------------- | ---------------------- | ------------------------- | ------------------ |
| **Retransmission**           | Lost packets           | An extra round trip       | `tad::transport` |
| **Resume**                   | Disconnects, restarts  | Saved state on disk       | `tad::transfer`  |
| **Forward error correction** | Loss without resending | Permanent extra bandwidth | Not a goal         |

---

## 4. Bitwise operations

`tad::common` (byte writer/reader), `tad::transfer` (chunk bitmap) and `tad::transport` (ACKs, flags) all use these.

### Byte order

The number `0x1234` in memory is `34 12` on x86 and ARM (little-endian), but network protocols send the most
significant byte first: `12 34` (big-endian, or "network byte order"). Shifts work on **values**, not on memory, so
the code below is correct on any machine, without asking which endianness it has:

```cpp
// encode: highest byte first
out.push_back(static_cast<std::uint8_t>(v >> 8));
out.push_back(static_cast<std::uint8_t>(v & 0xFF));

// decode: put each byte back in its place
std::uint32_t v = (std::uint32_t{b[0]} << 24) | (std::uint32_t{b[1]} << 16)
                | (std::uint32_t{b[2]} << 8)  |  std::uint32_t{b[3]};
```

**Trap: integer promotion.** In `b[0] << 24`, the `uint8_t` is promoted to *signed* `int` first. If `b[0] >= 0x80`,
the result doesn't fit, which is undefined behaviour in C++17. For `uint64_t`, shifting a promoted 32-bit `int` by 32
or more is also undefined. Widen to the target unsigned type **before** shifting, as above.

### Operations and where they appear

| Operation                  | Expression                              | Use in Tad-FT                             |
| -------------------------- | --------------------------------------- | ----------------------------------------- |
| Extract a byte             | `(v >> 8*i) & 0xFF`                   | Encoding integers                         |
| Set a flag                 | `flags \| ACK`                         | Packet flags                              |
| Test a flag                | `(flags & ACK) != 0`                  | Packet flags                              |
| Clear a flag               | `flags & ~ACK`                        | Packet flags                              |
| Pack two small fields      | `(version << 4) \| type`               | Compact headers (each field < 16)         |
| Find bit `i` in a bitmap | byte `i >> 3`, mask `1u << (i & 7)` | Received-chunk set, SACK bitmap           |
| Count set bits             | `x &= x - 1` clears the lowest; loop  | Transfer progress                         |
| XOR                        | `a ^ b`                               | Stream ciphers: `plaintext ^ keystream` |

`std::popcount` and the rest of `<bit>` are C++20. In C++17, use the loop above or `std::bitset<8>(x).count()`.

The bitmap is compact: a 100 GiB file in 256 KiB chunks has 409,600 chunks, and their state fits in 50 KiB.

Related arithmetic: the number of chunks is a **ceiling** division, `(size + chunk - 1) / chunk`. Use `uint64_t`
throughout, since 32 bits overflow at 4 GiB. Decide explicitly how an empty file behaves (0 chunks).

### Sequence numbers that wrap

A 32-bit counter eventually goes from `0xFFFFFFFF` back to 0, at which point `a < b` gives the wrong answer. The
fix is to compare by distance: `a` is newer than `b` if `a - b`, computed in `uint32_t`, is non-zero and less than
2³¹. Unsigned subtraction wraps by definition, so this is well-defined.

A 64-bit counter never wraps in practice and removes the problem for 4 extra bytes per packet. Start there.

---

## 5. Network cryptography

### What you want, and what provides it

| Goal              | Meaning                                   | Tool                          | In libsodium          |
| ----------------- | ----------------------------------------- | ----------------------------- | --------------------- |
| Confidentiality   | Others can't read it                      | Symmetric cipher              | via AEAD              |
| Integrity         | Changes are detected                      | MAC / AEAD tag                | via AEAD              |
| Authentication    | You know who you talk to                  | Signatures, known public keys | Ed25519, X25519       |
| Forward secrecy   | A key stolen later can't open old traffic | Temporary (ephemeral) keys    | `crypto_kx`, X25519 |
| Replay protection | An old valid message isn't accepted again | Counters                      | your code             |

### The building blocks

- **Hash** (BLAKE2b, SHA-256): a fixed-size fingerprint with no key. Anyone can compute one, so a hash sent next to
  the data catches accidents but **not attackers**, who simply recompute it.
- **MAC**: like a hash, but needs a shared key, so only key holders can produce it.
- **AEAD** (ChaCha20-Poly1305, AES-GCM): encrypts *and* authenticates in one step. It can also authenticate
  **associated data** that stays readable, such as a header with the chunk index. This is the default choice.
- **Key exchange** (X25519): two sides swap public keys and compute the same secret. A listener who sees both public
  keys can't.
- **Signature** (Ed25519): signed with the private key, checked by anyone with the public key.
- **KDF** (key derivation function): turns the shared secret into separate keys, for example one per direction.

Public-key operations are slow, so they only run in the handshake. Bulk data uses symmetric AEAD.

### The nonce rule

An AEAD takes a **nonce**, which isn't secret but must **never repeat with the same key**. ChaCha20 XORs the data
with a keystream generated from (key, nonce). Repeat the pair and the keystream repeats, so an attacker can XOR the
two ciphertexts and cancel it out: `c1 ^ c2 = p1 ^ p2`. It also lets them forge tags.

Safe options: a counter per key, or random 24-byte nonces with XChaCha20-Poly1305 (12 bytes is too short for random
nonces at volume).

This matters for **resume**. If the nonce is the chunk index, a key that outlives a reconnect could encrypt two
different contents under one nonce, for example when the file was edited in between. Deriving a fresh key on every
session handshake avoids this.

### The handshake

Plain key exchange stops listeners but not a **man in the middle**, who can run one exchange with each side. The fix
is to mix in long-term identity keys that are already known. The Noise protocol describes such patterns:

| Pattern | When                                                            | Round trips |
| ------- | --------------------------------------------------------------- | ----------- |
| `XX`  | Neither side knows the other's key yet; keys are sent encrypted | 1.5         |
| `IK`  | Initiator already knows the responder's key                     | 1           |

Both use ephemeral keys (forward secrecy) and identity keys (authentication). In Tad-FT this matters because the
**relay sits in the middle by design**. If the server hands out peers' public keys and nobody checks them, the server
can impersonate either side. Tad-FT accepts that risk by design: each user runs their own server, and the server
is the trust authority (like Tailscale's coordination server). Pinning the server's key and showing fingerprints
for manual checks (Phase 5) limit it.

### Two independent encryption layers

```
A ══════════════ end-to-end: file data, names, hashes ══════════════ B
A ──── control channel ──── server ──── control channel ──── B
          (registration, peer list, routing)
```

The server must read the second layer to do its job, and can't open the first. It still sees *who* talks to *whom*,
*when* and *how much*. Encryption doesn't hide that.

**Compose, don't invent.** Use libsodium's high-level functions, never write a cipher, and compare secret values with
`sodium_memcmp`, not `==`.

---

## 6. How Tad-FT sends a file

`tadft send laptop video.mp4`: 100 MiB, from agent A to agent B, 256 KiB chunks.

### Step by step

```
tadft       agent A (tadftd)           server            agent B (tadftd)
  │── send ────►│                         │                     │
  │             │ 1. read file, hash it,  │                     │
  │             │    build manifest       │                     │
  │             │◄═══ 2. end-to-end handshake (relayed) ═══════►│
  │             │──── 3. offer: encrypted manifest ────────────►│
  │             │◄─── 4. accept + chunks already held ──────────│  (empty if new)
  │             │──── 5. chunk 0, 1, 2, ... ───────────────────►│  verify, write, mark
  │             │◄─── 6. chunks stored ─────────────────────────│
  │◄─ progress ─│         ...             │                     │
  │             │──── 7. all chunks sent ──────────────────────►│  whole-file hash,
  │◄── done ────│◄─── 8. complete ──────────────────────────────│  rename temp file
```

1. **Manifest**: transfer id, name, size, chunk size, a hash per chunk (400 × 32 bytes = 12.5 KiB) and a whole-file
   hash. Reading is streamed, so a 100 GB file needs no more memory than a small one.
2. **Handshake** gives both agents fresh session keys.
3. **Offer**: encrypted, so the server sees only "A has something for B".
4. **Accept** carries B's bitmap. A new transfer and a resumed one use the **same path**, so resume isn't a special
   case.
5. B decrypts each chunk, checks its hash against the manifest, writes it at `index × chunk size` in a temp file, and
   **then** marks it received. Marking first could leave a chunk recorded but missing after a crash.
6. A learns what is safely stored.
7. B checks the whole file, then renames the temp file into place, so a half-finished file never appears under the
   real name.

Step 6 can't be skipped even over TCP. A TCP ACK only says that **the next machine's kernel** has the bytes, and here
that machine is the server. Only B can say that B has the chunk on disk.

### From file to packets

There are **two levels of splitting**, done by two libraries for two different reasons:

```
file            100 MiB = 104,857,600 bytes
                │  split by tad::transfer
chunk           400 × 262,144 bytes                    unit of hashing, encryption, resume
                │  + AEAD tag 16
                │  + message header ~30 (type, transfer id, chunk index, ...)
message         262,190 bytes
                │  split by tad::transport             (over TCP, the OS does this instead)
packet payload  225 × 1,161 bytes + 1 × 965 bytes      unit of loss and retransmission
                │  + transport header 23 + packet tag 16 = 1,200 bytes of UDP payload
                │  + UDP 8 + IPv4 20
IP packet       1,228 bytes, under the 1500-byte MTU
```

A possible UDP packet:

```
 bytes  field            purpose
   1    flags            data / ack / close ...
   8    session id       server: which session to forward to
   4    packet number    ACKs, loss detection, RTT
   8    stream offset    where the payload belongs
   2    payload length
1161    payload          piece of an encrypted chunk message
  16    packet tag       proves that a session member sent the packet
------
1200
```

For the whole file that's 90,333 packets, with headers and tags taking about 5.5% of the bytes sent. At 100 Mbit/s it takes roughly 9 seconds. One
packet per round trip would take 2 hours, which is why the window matters.

**Why two levels?** Suppose the chunk were the only unit, and any missing packet meant resending the chunk. At 1%
loss, all 226 packets arrive together only 0.99²²⁶ ≈ **10%** of the time, so most chunks would be resent over and over.
In the other direction, tracking resume state and hashes per packet would mean 90,333 records instead of 400.

|               | Chunk                                | Packet                                        |
| ------------- | ------------------------------------ | --------------------------------------------- |
| Library       | `tad::transfer`                    | `tad::transport`                            |
| Size          | ~256 KiB                             | ~1200 bytes                                   |
| Identified by | Chunk index                          | Packet number, stream offset                  |
| Checked with  | Hash and AEAD tag                    | Packet tag, UDP checksum                      |
| State lives   | **On disk**, survives restarts | **In memory**, dies with the connection |
| Recovers from | Disconnect, crash, reboot            | Loss, reordering, duplicates                  |

### When things go wrong

| Event                       | What happens                                                                                               |
| --------------------------- | ---------------------------------------------------------------------------------------------------------- |
| A packet is lost            | Later ACKs show the gap; A resends those bytes in a **new** packet. `tad::transfer` never notices. |
| Packets arrive out of order | B buffers them by stream offset and delivers in order.                                                     |
| A packet arrives twice      | Its packet number was already seen; drop it, but still ACK it (the first ACK may be lost).                 |
| B's disk is slow            | B's receive window shrinks and A slows down.                                                               |
| The CGNAT changes A's port  | The session id still matches and the packet tag verifies; the server updates A's address.                  |
| The connection drops        | Transport state is gone. Reconnect, new handshake, B sends its bitmap, A continues.                        |
| Agent B is killed           | Same, with the bitmap loaded from disk. At worst a few chunks are sent again.                              |
| A chunk fails its check     | Discard it and request it again. Repeated failures mean a bug or an attack: abort.                         |
| The source file changed     | The manifest no longer matches. Detect it (size, modification time, hash) and start over.                  |

### What the relay does

- **TCP (Phase 3)**: the server reads a frame from A and writes it to B. If B is slower than A, the server must **stop
  reading from A** once B's outgoing queue reaches a limit. Otherwise the file piles up in the server's memory. This is
  *backpressure*.
- **UDP (Phase 6)**: the server looks up the session id and forwards the datagram. It keeps no reliability state.
  ACKs and retransmissions are between A and B, so the measured RTT covers A → server → B and back.

### Which phase covers what

| Phase | From this document                                       |
| ----- | -------------------------------------------------------- |
| 0–1  | Byte order and shifts, framing, length limits            |
| 1     | TCP connections, heartbeats, reconnecting                |
| 3     | Chunks, hashes, backpressure                             |
| 4     | Manifest, bitmap, resume                                 |
| 5     | Handshake, AEAD, nonces, trust                           |
| 6     | Sequence numbers, SACK, RTO, windows, congestion control |
| 6     | NAT mappings, session ids, MTU, relaying datagrams       |

---

## 7. Open design decisions

Not needed now, but worth keeping in mind.

1. **Can plain AIMD beat the TCP relay on a lossy link? (Phase 6)** This is a goal of Phase 6, and AIMD alone
   probably won't reach it. Its throughput is limited to roughly `1.22 × packet size / (RTT × √loss)`: about 1.8 Mbit/s
   at 1% loss and 80 ms. Over UDP the control loop spans the full A → server → B path, while the TCP relay has two
   shorter loops, each with its own lower RTT, and modern TCP is usually better than plain AIMD. Put congestion control
   behind a small interface, start with AIMD, and expect to try something less loss-sensitive, such as a BBR-style
   algorithm.
2. **What authenticates UDP packets? (Phases 5–6)** Chunk encryption protects file data, but not transport headers.
   Without a per-packet tag, someone could forge ACKs or close messages. The server also needs to verify session
   membership, yet it can't hold the end-to-end key. That suggests a separate agent ↔ server key for the packet tag,
   and possibly end-to-end protection of the transport header as well.
3. **Chunk AEAD or `crypto_secretstream`? (Phase 5)** `secretstream` manages nonces for you but is strictly
   sequential. AEAD per chunk allows any order, with the chunk index and transfer id as associated data, but nonces
   become your responsibility.
4. **Should file data share the control connection? (Phase 3)** The plan currently says yes. A large chunk message then
   delays heartbeats behind it, and backpressure on file data also pauses control messages. Alternatives are a second
   TCP connection for data, or sending chunks as smaller messages.
5. **Chunk size (Phases 3–4).** Smaller loses less work on interruption; larger means a smaller manifest. At 256 KiB, a
   100 GiB file needs 12.5 MiB of hashes, which won't fit in one control message. Options are a chunk size that grows
   with file size, sending the manifest in parts, or sending each hash with its chunk.

## Further reading

- RFC 9293 (TCP), RFC 768 (UDP), RFC 6298 (retransmission timeout), RFC 2018 (SACK)
- RFC 9000 (QUIC) and **RFC 9002** (QUIC loss detection and congestion control), the closest model for Phase 6
- [Noise Protocol Framework](https://noiseprotocol.org/noise.html) and the
  [libsodium documentation](https://doc.libsodium.org/)
- [High Performance Browser Networking](https://hpbn.co/), chapters 1–3, for TCP and UDP intuition
- Wireshark: capture a `curl` request and find the handshake, sequence numbers and ACKs yourself
