# Tad-FT — Protocol

The wire format of Tad-FT: how messages are framed, what every header contains, and which messages exist. The
networking background is in [NETWORKING.md](../base/NETWORKING.md), the overview flows are in
[ARCHITECTURE.md](ARCHITECTURE.md), and every flow with its failure cases is in [FLOWS.md](FLOWS.md).

The Tad-FT specification is written during Phase 1, and grows with every phase that adds messages. Until then this
document holds **examples from existing protocols**: how HTTP, SSH and SMB answer the same questions Tad-FT has to
answer.

1. [What a protocol specification defines](#1-what-a-protocol-specification-defines)
2. [HTTP/1.1: text, one request at a time](#2-http11-text-one-request-at-a-time)
3. [HTTP/2: binary frames and streams](#3-http2-binary-frames-and-streams)
4. [SSH and SFTP: packets, message numbers, request ids](#4-ssh-and-sftp-packets-message-numbers-request-ids)
5. [SMB2: a fixed 64-byte header](#5-smb2-a-fixed-64-byte-header)
6. [Side by side](#6-side-by-side)
7. [Tad-FT wire format](#7-tad-ft-wire-format)

Hex dumps use one pair of digits per byte. Byte order is **big-endian** unless a section says otherwise.

---

## 1. What a protocol specification defines

| Part                       | Question it answers                                                        |
| -------------------------- | -------------------------------------------------------------------------- |
| **Connection start** | How do both sides know they speak the same protocol and version?           |
| **Framing**          | Where does one message end and the next begin, on a byte stream like TCP?  |
| **Header**           | Which fields does every message carry: type, length, request id, flags?    |
| **Message types**    | Which messages exist, which number each has, and what their body contains? |
| **Encoding rules**   | Byte order, integer sizes, how strings and byte arrays are written         |
| **Request matching** | How a response finds its request when several are outstanding              |
| **Errors**           | How a failure is reported, and which failures close the connection         |
| **Limits**           | Maximum message size, maximum outstanding requests                         |
| **Extensibility**    | What a receiver does with an unknown type, flag or version                 |

---

## 2. HTTP/1.1: text, one request at a time

Specification: RFC 9112 (message format) and RFC 9110 (methods, status codes, header meanings).

### Framing

A message is text lines ending in `\r\n`. The **header ends at the first empty line**. The body length comes from a
header:

```
PUT /inbox/report.pdf HTTP/1.1\r\n            start line: method, target, version
Host: relay.example.org\r\n                   header fields: "Name: value"
Content-Type: application/octet-stream\r\n
Content-Length: 1048576\r\n                   body length in bytes
\r\n                                          empty line: end of header
<1,048,576 bytes of file data>                body
```

The response has the same shape, with a status line instead of a request line:

```
HTTP/1.1 201 Created\r\n
Content-Length: 0\r\n
\r\n
```

If the sender doesn't know the length in advance, it uses `Transfer-Encoding: chunked`. The body is then a series
of pieces, each prefixed with its size in hexadecimal, and a piece of size 0 ends the body:

```
1a\r\n                                        26 bytes follow
abcdefghijklmnopqrstuvwxyz\r\n
0\r\n                                         end of body
\r\n
```

### Header fields and message types

- **Message type**: the **method** in a request (`GET`, `PUT`, `POST`, `DELETE`, `HEAD`, …), and the **status code**
  in a response (`200 OK`, `206 Partial Content`, `404 Not Found`, …). The first digit of a status code gives its
  class: 2 = success, 4 = client error, 5 = server error.
- **Version**: written in every start line (`HTTP/1.1`).
- **Request id**: none. Responses come back **in the order of the requests**, so a slow response delays all later
  ones on the same connection (head-of-line blocking). Browsers open several connections to work around it.
- Everything else (length, content type, caching, authentication) is a named header field. Receivers ignore fields
  they don't know, which is how HTTP gained new features for 30 years without a new version.

### Resuming a download

A client that already has the first 512 KiB asks for the rest:

```
GET /files/report.pdf HTTP/1.1\r\n
Range: bytes=524288-\r\n
\r\n

HTTP/1.1 206 Partial Content\r\n
Content-Range: bytes 524288-1048575/1048576\r\n
Content-Length: 524288\r\n
\r\n
<the remaining 524,288 bytes>
```

### Lessons

- Text is easy to read in a capture, but parsing it is harder than it looks: line endings, upper/lower case, spaces,
  numbers written as text, header size limits.
- **There must be exactly one way to find the length.** A message with both `Content-Length` and
  `Transfer-Encoding` is the basis of *request smuggling* attacks: a proxy and a server disagree on where the message
  ends, and an attacker hides a second request inside the first.

---

## 3. HTTP/2: binary frames and streams

Specification: RFC 9113. Same methods, status codes and header meanings as HTTP/1.1; only the wire format is new.

### Connection start

The client first sends a fixed 24-byte **preface**, `PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n`, followed by a `SETTINGS`
frame. The preface looks like an invalid HTTP/1.1 request, so a server that only speaks HTTP/1.1 fails immediately
instead of misreading binary data. Over TLS, both sides agree on HTTP/2 during the TLS handshake instead (ALPN,
protocol name `h2`).

### Frame layout

Every frame has a **9-byte header**:

| Offset | Size    | Field             | Meaning                                                                |
| ------ | ------- | ----------------- | ---------------------------------------------------------------------- |
| 0      | 3 bytes | Length            | Payload length, **not counting** the 9-byte header. 24 bits      |
| 3      | 1 byte  | Type              | Which kind of frame                                                    |
| 4      | 1 byte  | Flags             | Meaning depends on the type                                            |
| 5      | 1 bit   | R                 | Reserved: sent as 0, ignored when received                             |
| 5      | 31 bits | Stream identifier | Which request/response this frame belongs to; 0 = the whole connection |
| 9      | Length  | Payload           |                                                                        |

The default **maximum payload is 16,384 bytes** (2¹⁴). Each side may announce a larger limit in `SETTINGS`, up to
2²⁴ − 1. A frame larger than the announced limit is a connection error.

### Message types

| Type    | Name              | Purpose                                                                                  |
| ------- | ----------------- | ---------------------------------------------------------------------------------------- |
| `0x0` | `DATA`          | Body bytes                                                                               |
| `0x1` | `HEADERS`       | Start a request or response: method, path, status, header fields (compressed with HPACK) |
| `0x2` | `PRIORITY`      | Old priority scheme, now deprecated                                                      |
| `0x3` | `RST_STREAM`    | Cancel one stream, with an error code                                                    |
| `0x4` | `SETTINGS`      | Connection parameters (max frame size, flow control window, …)                          |
| `0x5` | `PUSH_PROMISE`  | Server announces a response the client didn't ask for                                    |
| `0x6` | `PING`          | Liveness check and RTT measurement; the other side echoes it                             |
| `0x7` | `GOAWAY`        | Graceful shutdown: "I process nothing after stream N"                                    |
| `0x8` | `WINDOW_UPDATE` | Flow control: "you may send N more bytes"                                                |
| `0x9` | `CONTINUATION`  | Rest of a header block that didn't fit in one frame                                      |

Flags examples: `END_STREAM` (`0x1`) on `DATA` or `HEADERS` marks the last frame of that side of the stream; `ACK`
(`0x1`) on `SETTINGS` and `PING` marks the reply.

**A receiver must ignore frame types it doesn't know.** This rule is what lets extensions add new frame types
without breaking old implementations.

### Examples

```
00 00 08  06  00  00 00 00 00  01 02 03 04 05 06 07 08
length 8  PING  no flags  stream 0  8 bytes of opaque data, echoed back with flag ACK

00 00 00  04  01  00 00 00 00
length 0  SETTINGS  ACK  stream 0                        "I received your settings"

00 40 00  00  01  00 00 00 01  <16,384 bytes>
16,384    DATA  END_STREAM  stream 1                     last piece of the body of request 1
```

### Streams

A **stream** is one request plus its response. Each has an id, so many streams interleave on one connection and a
slow response no longer blocks the others. The client numbers the streams it opens with **odd** ids (1, 3, 5, …)
and the server uses **even** ones, so the two sides never pick the same id without having to coordinate.

---

## 4. SSH and SFTP: packets, message numbers, request ids

Specifications: RFC 4251 (data types), RFC 4253 (transport and packet format), RFC 4250 (number ranges), RFC 4254
(channels). SFTP: `draft-ietf-secsh-filexfer-02` (version 3, the one OpenSSH implements).

### Connection start

Before any binary data, each side sends one line of text with its version:

```
SSH-2.0-OpenSSH_9.6\r\n
```

`SSH-2.0` is the protocol version; the rest names the software. Then both sides exchange `KEXINIT` (supported
algorithms), run a key exchange, and send `NEWKEYS`. Every packet after that is encrypted and authenticated.

### Data types

RFC 4251 defines a small set of types that every message is built from. Tad-FT's `ByteWriter` and `ByteReader`
implement almost the same set:

| Type                   | Encoding                                                                              |
| ---------------------- | ------------------------------------------------------------------------------------- |
| `byte`, `boolean`  | 1 byte                                                                                |
| `uint32`, `uint64` | 4 or 8 bytes, big-endian                                                              |
| `string`             | `uint32` length, then that many bytes (also used for binary data)                   |
| `name-list`          | A `string` with comma-separated names, e.g. `"aes256-gcm@openssh.com,aes128-ctr"` |
| `mpint`              | Big integer, as a `string` in two's complement                                      |

### Packet layout

| Field              | Size                                   | Meaning                                                            |
| ------------------ | -------------------------------------- | ------------------------------------------------------------------ |
| `packet_length`  | `uint32`                             | Length of the packet **not counting** this field or the MAC  |
| `padding_length` | `byte`                               | Length of the random padding                                       |
| payload            | `packet_length - padding_length - 1` | The message; its **first byte is the message number**        |
| random padding     | 4 to 255 bytes                         | Makes the total a multiple of the cipher's block size (at least 8) |
| MAC                | depends on the algorithm               | Authentication tag over the packet                                 |

Implementations must accept packets of at least **35,000 bytes** in total; larger limits are an implementation
choice.

Example, before encryption: `SSH_MSG_SERVICE_REQUEST` (number 5) asking for `"ssh-userauth"`. The payload is 1 + 4 +
12 = 17 bytes; with 10 bytes of padding, the length fields and padding add up to 32 bytes, a multiple of 16:

```
00 00 00 1C                                       packet_length = 28
0A                                                padding_length = 10
05                                                message number: SERVICE_REQUEST
00 00 00 0C 73 73 68 2D 75 73 65 72 61 75 74 68   string "ssh-userauth"
<10 random bytes>                                 padding
<MAC>
```

### Message numbers

RFC 4250 assigns **ranges** to the layers of the protocol, so each layer can add messages without colliding with the
others:

| Range    | Layer                         | Examples                                                                                                      |
| -------- | ----------------------------- | ------------------------------------------------------------------------------------------------------------- |
| 1–19    | Transport, generic            | 1 `DISCONNECT`, 2 `IGNORE`, 3 `UNIMPLEMENTED`, 4 `DEBUG`, 5 `SERVICE_REQUEST`, 6 `SERVICE_ACCEPT` |
| 20–29   | Algorithm negotiation         | 20 `KEXINIT`, 21 `NEWKEYS`                                                                                |
| 30–49   | Key exchange method           | 30 `KEXDH_INIT`, 31 `KEXDH_REPLY` (the same numbers mean other things in other methods)                   |
| 50–59   | User authentication, generic  | 50 `USERAUTH_REQUEST`, 51 `USERAUTH_FAILURE`, 52 `USERAUTH_SUCCESS`                                     |
| 60–79   | Authentication method         | 60 `USERAUTH_PK_OK` for public keys                                                                         |
| 80–89   | Connection, generic           | 80 `GLOBAL_REQUEST`, 81 `REQUEST_SUCCESS`, 82 `REQUEST_FAILURE`                                         |
| 90–127  | Channels                      | 90 `CHANNEL_OPEN`, 93 `CHANNEL_WINDOW_ADJUST`, 94 `CHANNEL_DATA`, 97 `CHANNEL_CLOSE`                  |
| 128–191 | Reserved for client protocols |                                                                                                               |
| 192–255 | Local extensions              |                                                                                                               |

A receiver that gets a number it doesn't know answers `UNIMPLEMENTED`, quoting the sequence number of the packet it
couldn't handle, and carries on.

**Channels** multiplex one connection, like HTTP/2 streams: a shell, a port forward and an SFTP session each get a
channel number, and `CHANNEL_DATA` carries the channel number plus a `string` of data. `CHANNEL_WINDOW_ADJUST` is
per-channel flow control.

### SFTP: a file protocol inside a channel

SFTP is the closest existing example of what Tad-FT does. Its packets travel as data inside one SSH channel, and have
their own small header:

| Field          | Size       | Meaning                                                                                    |
| -------------- | ---------- | ------------------------------------------------------------------------------------------ |
| `length`     | `uint32` | Length of the rest of the packet                                                           |
| `type`       | `byte`   | Message type                                                                               |
| `request-id` | `uint32` | Chosen by the client; the response carries the same id. Absent in `INIT` and `VERSION` |
| body           | rest       | Depends on the type                                                                        |

| Type | Name        | Body                                                                    |
| ---- | ----------- | ----------------------------------------------------------------------- |
| 1    | `INIT`    | Client's protocol version                                               |
| 2    | `VERSION` | Server's protocol version, plus extensions                              |
| 3    | `OPEN`    | `string` path, `uint32` flags (read, write, create, …), attributes |
| 4    | `CLOSE`   | `string` handle                                                       |
| 5    | `READ`    | `string` handle, `uint64` offset, `uint32` length                 |
| 6    | `WRITE`   | `string` handle, `uint64` offset, `string` data                   |
| 101  | `STATUS`  | `uint32` code, `string` message, `string` language tag            |
| 102  | `HANDLE`  | `string` handle (answer to `OPEN`)                                  |
| 103  | `DATA`    | `string` data (answer to `READ`)                                    |

Status codes: 0 `OK`, 1 `EOF`, 2 `NO_SUCH_FILE`, 3 `PERMISSION_DENIED`, 4 `FAILURE`, 5 `BAD_MESSAGE`,
8 `OP_UNSUPPORTED`.

Requests use numbers below 100 and responses numbers above 100. A download is a series of `READ` requests at
increasing offsets; the client keeps several outstanding at once, so the link stays busy. Resuming is just reading
from a later offset. Example: read 32 KiB at offset 1 MiB, with request id 7:

```
00 00 00 19                     length = 25
05                              READ
00 00 00 07                     request-id 7
00 00 00 04 00 00 00 01         handle: string of 4 bytes, here 00 00 00 01
00 00 00 00 00 10 00 00         offset 1,048,576
00 00 80 00                     length 32,768
```

The answer is `DATA` (103) with request id 7, or `STATUS` with `EOF` past the end of the file.

---

## 5. SMB2: a fixed 64-byte header

Specification: Microsoft's `[MS-SMB2]` (Server Message Block Protocol Versions 2 and 3). Used by Windows file sharing over TCP port 445.

### Framing and connection start

Each message is preceded by a 4-byte header: one zero byte, then a **24-bit length** (big-endian). The first message is `NEGOTIATE`: the client lists the versions it supports (*dialects*: `0x0202`, `0x0210`, `0x0300`, `0x0302`, `0x0311`),
and the server picks one. Authentication follows with `SESSION_SETUP`.

### Header

**All SMB2 fields are little-endian**, unlike the other protocols here, because SMB comes from the Windows and x86 world. "Network byte order" is a convention, not a law; what matters is that the specification says which one.

| Offset | Size | Field                                  | Meaning                                                                                                 |
| ------ | ---- | -------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| 0      | 4    | `ProtocolId`                         | Magic bytes `FE 53 4D 42` (`\xFE` `S` `M` `B`). SMB1 used `FF`, SMB3 encryption uses `FD` |
| 4      | 2    | `StructureSize`                      | Always 64: the header's own size, as a sanity check                                                     |
| 6      | 2    | `CreditCharge`                       | How many credits this request uses (large reads and writes cost more)                                   |
| 8      | 4    | `Status`                             | In a response: the result as an NTSTATUS code                                                           |
| 12     | 2    | `Command`                            | Message type                                                                                            |
| 14     | 2    | `CreditRequest` / `CreditResponse` | Credits asked for, or granted                                                                           |
| 16     | 4    | `Flags`                              | E.g. `0x1` = this is a response, `0x8` = signed                                                     |
| 20     | 4    | `NextCommand`                        | Offset of the next message when several are packed together ("compounding"), else 0                     |
| 24     | 8    | `MessageId`                          | Request id; the response carries the same one                                                           |
| 32     | 4    | `Reserved`                           | Sent as 0 (`AsyncId` replaces this and `TreeId` in asynchronous responses)                          |
| 36     | 4    | `TreeId`                             | Which share this concerns                                                                               |
| 40     | 8    | `SessionId`                          | Which authenticated session                                                                             |
| 48     | 16   | `Signature`                          | Message signature, when signing is on                                                                   |

A body follows, starting with its own `StructureSize`.

### Message types

Requests and responses share a command number; the response flag tells them apart.

| Command    | Name                     |  | Command    | Name                |
| ---------- | ------------------------ | - | ---------- | ------------------- |
| `0x0000` | `NEGOTIATE`            |  | `0x0008` | `READ`            |
| `0x0001` | `SESSION_SETUP`        |  | `0x0009` | `WRITE`           |
| `0x0002` | `LOGOFF`               |  | `0x000A` | `LOCK`            |
| `0x0003` | `TREE_CONNECT`         |  | `0x000B` | `IOCTL`           |
| `0x0004` | `TREE_DISCONNECT`      |  | `0x000C` | `CANCEL`          |
| `0x0005` | `CREATE` (open a file) |  | `0x000D` | `ECHO`            |
| `0x0006` | `CLOSE`                |  | `0x000E` | `QUERY_DIRECTORY` |
| `0x0007` | `FLUSH`                |  | `0x000F` | `CHANGE_NOTIFY`   |

`READ` and `WRITE` carry a file id, a 64-bit offset and a length, like SFTP. Errors are NTSTATUS codes, for example
`0x00000000` `STATUS_SUCCESS`, `0xC0000022` `STATUS_ACCESS_DENIED`, `0xC0000034` `STATUS_OBJECT_NAME_NOT_FOUND`,
`0xC0000011` `STATUS_END_OF_FILE`.

**Credits** are SMB's flow control for requests: a client may only have as many requests outstanding as the server has granted credits, and every response grants new ones. A busy server can slow clients down by granting fewer.

### Example

The start of a `READ` request with message id 5. The magic and the little-endian numbers are easy to spot:

```
00 00 00 71                     direct TCP header: length 113 (64 header + 49 body)
FE 53 4D 42                     ProtocolId
40 00                           StructureSize 64          (0x0040, little-endian)
01 00                           CreditCharge 1
00 00 00 00                     Status 0 (requests carry 0)
08 00                           Command READ              (0x0008)
...
05 00 00 00 00 00 00 00         MessageId 5
...
```

---

## 6. Side by side

|                    | HTTP/1.1                 | HTTP/2                           | SSH                         | SFTP                      | SMB2                       |
| ------------------ | ------------------------ | -------------------------------- | --------------------------- | ------------------------- | -------------------------- |
| Encoding           | Text                     | Binary                           | Binary                      | Binary                    | Binary                     |
| Connection start   | None                     | 24-byte preface + `SETTINGS`   | Version line + key exchange | `INIT` / `VERSION`    | `NEGOTIATE`              |
| Version            | In every message         | Once, at start                   | Once, at start              | Once, at start            | Once, at start             |
| Length field       | Header field, or chunked | 24 bits, excludes header         | 32 bits, excludes itself    | 32 bits, excludes itself  | 24 bits, before the header |
| Maximum size       | Implementation's choice  | 16 KiB, negotiable               | ≥ 35,000 bytes             | Implementation's choice   | Negotiated                 |
| Type field         | Method / status code     | 8 bits                           | 8 bits, ranges per layer    | 8 bits                    | 16 bits                    |
| Request id         | None (in order)          | 31-bit stream id                 | Channel number              | 32-bit request id         | 64-bit message id          |
| Response marked by | Status line              | Stream id                        | Separate numbers            | Separate numbers (> 100)  | Flag bit                   |
| Errors             | Status code              | `RST_STREAM`, `GOAWAY` codes | `DISCONNECT` reason       | `STATUS` codes          | NTSTATUS in header         |
| Unknown type       | Unknown method: `501`  | Ignored                          | `UNIMPLEMENTED` reply     | `OP_UNSUPPORTED` status | Error status               |
| Byte order         | –                       | Big-endian                       | Big-endian                  | Big-endian                | Little-endian              |

Common patterns:

- **Agree on the version once, at the start**, and reject a peer that doesn't speak it before parsing anything else.
- **Length first**, so the reader knows how many bytes to wait for, **with a maximum** the reader enforces.
- **A type number** chosen from a table in the specification. Numbers are never reused for something else.
- **An id that ties a response to its request**, so several requests can be outstanding at once.
- **Reserved fields and bits** are sent as 0 and ignored when received, so a later version can give them a meaning.
- **A rule for unknown types**, decided up front.

---

## 7. Tad-FT wire format

The specification of Tad-FT's own protocol, written as decisions are made during Phase 1. Sections not written yet
are listed in the checklist at the end.

### 7.1 Encoding

- All integers are unsigned and **big-endian** (network byte order), written field by field. Structs are never copied
  onto the wire as they are in memory.
- Integer types: `u8`, `u16`, `u24`, `u32`, `u64`, of 1, 2, 3, 4 and 8 bytes. `u24` is used only for the frame length.
- `bytes`: a `u32` length, then that many bytes. `string`: the same, with the bytes holding UTF-8 text. This is the
  encoding of `ByteWriter::write_bytes`/`write_string`.

### 7.2 Frame layout (decided 2026-12-23)

Every message on a stream connection (CLI ↔ agent, agent ↔ server over TCP) travels as one **frame**: a fixed 7-byte
header, then the payload.

| Offset | Size       | Field          | Meaning                                                                           |
| ------ | ---------- | -------------- | --------------------------------------------------------------------------------- |
| 0      | `u24`    | `length`     | Payload length in bytes. **Counts only the payload**, not the 7-byte header |
| 3      | `u8`     | `type`       | Message type; says how to read the payload                                        |
| 4      | `u8`     | `flags`      | Bit flags; see [Flags](#flags)                                                     |
| 5      | `u16`    | `request_id` | Ties a response to its request; rules in 7.7                                      |
| 7      | `length` | payload        | The message's own fields, in the order its definition gives                       |

```
 offset   0        3      4       5             7
          ┌────────┬──────┬───────┬─────────────┬──────────────────────────┐
          │ length │ type │ flags │ request_id  │ payload (length bytes)   │
          │  u24   │  u8  │  u8   │    u16      │                          │
          └────────┴──────┴───────┴─────────────┴──────────────────────────┘
          └────────────── header, 7 bytes ──────┘
```

Every frame has all three header fields; there are no optional header fields. Anything specific to a message (a
transfer id, a name, file data) is a field of its payload, as in SFTP.

#### Size limits

- The payload is at most **1 MiB = 1,048,576 bytes** (`length` ≤ `0x100000`). The limit is fixed in the protocol, not
  negotiated. A whole frame is therefore at most 1,048,583 bytes.
- `length` = 0 is valid: a message with no fields has an empty payload.
- The limit applies to the whole payload, not to each field. A payload may be 1 MiB of raw bytes, but a `bytes` or
  `string` field also needs its 4-byte length, and other fields need room too. A single `string` field alone in a
  payload can therefore hold at most 1,048,572 bytes.
- A `u24` could express up to 16,777,215 (`0xFFFFFF`), so the limit is a separate check: a receiver must reject any
  `length` above `0x100000` **as soon as it has read the header**, before waiting for or allocating the payload.

#### Flags

No flag is defined yet. Senders set all 8 bits to 0. Receivers **ignore** bits they don't know; this is a
development-phase rule and may become stricter before the first release.

#### Reading frames from a stream

TCP delivers bytes, not frames: one read may return part of a frame, exactly one frame, or several frames. A reader
keeps unparsed bytes in a buffer and repeats:

1. Fewer than 7 bytes buffered: wait for more.
2. Decode the header. If `length` > 1,048,576, the stream is invalid.
3. Fewer than 7 + `length` bytes buffered: wait for more.
4. Take the 7 + `length` bytes as one frame, remove them from the buffer, and go back to step 1.

What happens after an invalid stream (close the connection, with or without a `Status` first) is defined
in 7.7.

#### Examples

These examples show framing only: `0x01` is `Hello` (7.6), but `"hello"` isn't a valid `Hello` payload.

```
00 00 05  01  00  00 01  68 65 6C 6C 6F      length 5, type 0x01, no flags, request id 1, payload "hello"
00 00 00  01  00  00 02                      length 0: header only, 7 bytes in total
10 00 00  …                                  length 1,048,576: the largest valid payload
10 00 01  …                                  length 1,048,577: invalid, rejected after the 7-byte header
```

### 7.3 Message types (decided 2026-12-23)

`type` is a `u8`. Requests and responses have **separate type numbers** (as in SFTP), for example `Ping` and
`PingAck`. The exception is the generic `Status` reply, which can answer any request (see 7.5).

#### Ranges

A type's range says **which program reads it**. The ranges may still change while the protocol is in development.

| Range          | Read by                                      | Used for                                                   | Phase |
| -------------- | -------------------------------------------- | ---------------------------------------------------------- | ----- |
| `0x00`       | nobody                                       | Never valid, so an all-zero buffer fails loudly            | —    |
| `0x01–0x0F` | any connection                               | Connection basics: hello, status, ping, goodbye            | 1     |
| `0x10–0x1F` | agent ↔ server, before encryption           | Key exchange and authentication (reserved)                 | 5     |
| `0x20–0x3F` | agent ↔ server                              | Registry and routing: peer list, relay envelope            | 2–3  |
| `0x40–0x7F` | agent ↔ agent, only inside a relay envelope | Transfer, get, resume                                      | 3–4  |
| `0x80–0xBF` | CLI ↔ agent (local IPC)                     | Agent info, peers, send, get, progress, cancel             | 1–4  |
| `0xC0–0xEF` | —                                           | Unassigned, for a category not thought of yet              | —    |
| `0xF0–0xFF` | —                                           | Experiments in development builds; never sent by a release | —    |

Each connection accepts only the ranges below. A frame with any other type is refused **before its payload is
parsed**, which makes the range check the first line of defence against untrusted input. The connection is then
closed (7.7).

| Connection                               | Accepted types                 |
| ---------------------------------------- | ------------------------------ |
| Agent ↔ server, both directions         | `0x01–0x3F`                 |
| CLI ↔ agent, both directions            | `0x01–0x0F`, `0x80–0xBF` |
| Inside a relay envelope (agent ↔ agent) | `0x40–0x7F`, and `Status` (`0x03`) |

#### Numbering rules

- Inside a range, numbers are assigned from the bottom up, leaving gaps between features so that related messages
  stay together.
- A number that has been in a release is **never reused** for another message, even after its message is removed.
  The message table keeps it, marked *retired* (like protobuf's `reserved`).

### 7.4 Relay envelope (decided 2026-12-23)

Agent-to-agent messages (`0x40–0x7F`) never travel bare. The sending agent wraps the message in a `RelayTo`. The
server looks up the target, puts the **real sender's** name into a `RelayFrom` and forwards the inner frame
unchanged.

| Type     | Name          | Direction       | Payload                                                                    |
| -------- | ------------- | --------------- | -------------------------------------------------------------------------- |
| `0x30` | `RelayTo`   | agent → server | `string peer` (target agent's name), `bytes frame`                     |
| `0x31` | `RelayFrom` | server → agent | `string peer` (sending agent's name, set by the server), `bytes frame` |

```
A ── RelayTo   { peer = "MACBOOK",   frame } ──► server ── RelayFrom { peer = "DESKTOP-A", frame } ──► B
```

Rules:

- `frame` is a **complete frame** (7-byte header and payload) whose type is in `0x40–0x7F`, or a
  `Status` (`0x03`) that answers one. Its request id belongs to A and B and travels end to end unchanged, so the server translates no ids and keeps no table of them.
- The server reads **only the envelope** and never parses `frame`. From Phase 5, `frame` is ciphertext between A and
  B, so the server couldn't parse it anyway. The receiving agent checks the inner frame: its `length` must match
  the size of `frame`, and its type must be in `0x40–0x7F` or be `Status`.
- The server fills `RelayFrom.peer` from the registry entry of the connection the `RelayTo` arrived on, **never from
  the `RelayTo`**. This is how the server "stamps the sender", so an agent can't claim to be someone else.
- The server accepts `RelayTo` only from agents and sends only `RelayFrom`. It refuses a `RelayFrom` from an agent
  and a `RelayTo` to the sender itself.
- If the target isn't connected, the server answers `Status` `PEER_NOT_CONNECTED` (200) with the
  **envelope's** request id, because it can't see the inner one. The agent then fails the inner request it sent in
  that envelope. To do so, it keeps the envelope's id with the pending inner request.
- A successful `RelayTo` gets **no answer** from the server. What matters is the inner request, and the peer answers
  that. The envelope's id counts as pending until its inner request finishes. If the inner frame is not a request,
  no answer is awaited and its envelope id is free at once.
- **Size.** The whole envelope must fit in the 1 MiB payload: 4 + `len(peer)` + 4 + `len(frame)` ≤ 1,048,576.
  An inner frame can therefore be at most 1,048,568 − `len(peer)` bytes, and its payload at most 1,048,561 −
  `len(peer)` bytes. Phase 3's chunk size must leave room for this, and Phase 5 adds encryption overhead on top.

Example: A sends a `RelayTo` for agent `MAC`, wrapping an inner frame of type `0x40` with an empty payload. The
inner message is illustrative only, and both request ids are arbitrary.

```
00 00 12  30  00  00 05        header: length 18, type 0x30 RelayTo, no flags, request id 5
00 00 00 03  4D 41 43          peer: string "MAC"
00 00 00 07                    frame: bytes, length 7
00 00 00  40  00  00 07        inner frame: length 0, type 0x40, no flags, request id 7
```

### 7.5 Status codes (decided 2026-12-23)

`Status` (`0x03`) answers any request. Its payload is `u16 code`, then `string message`. Programs act on `code`
only. `message` is human-readable text for logs and the CLI, and may be empty.

There are no message types for rejections: a refused offer or `get` is answered with a `Status` and a 300-range
code. (The earlier `Error`, `TransferReject` and `GetReject` messages are gone.)

Codes are grouped in hundreds, so a code's range shows where a failure came from. A receiver that doesn't know a
code treats it as a general failure of that code's range.

| Code | Name                      | Meaning                                                                                         | Phase          |
| ---- | ------------------------- | ----------------------------------------------------------------------------------------------- | -------------- |
| 0    | `OK`                    | The request succeeded, and it has no other response                                             | 1              |
| 1    | `UNKNOWN_TYPE`          | The type is in an accepted range but isn't defined                                              | 1              |
| 2    | `MALFORMED`             | The payload doesn't decode (truncated, bytes left over, or a field value out of range)          | 1              |
| 3    | `TYPE_NOT_ALLOWED`      | The type isn't accepted on this connection, or not in its current state (e.g. before `Hello`) | 1              |
| 4    | `UNSUPPORTED_VERSION`   | The receiver doesn't speak the protocol version in `Hello` or `IpcHello`                    | 1              |
| 5    | `FRAME_TOO_LARGE`       | `length` is above 1 MiB                                                                       | 1              |
| 6    | `INTERNAL_ERROR`        | The receiver failed for its own reasons; the request may work later                             | 1              |
| 100  | `WRONG_JOIN_KEY`        | `Hello` had a wrong or empty join key                                                         | 1              |
| 101  | `NAME_IN_USE`           | Another connected agent already has this name                                                   | 1              |
| 102  | `BAD_TOKEN`             | `IpcHello` had a wrong token                                                                  | 1              |
| 200  | `PEER_NOT_CONNECTED`    | The target of a `RelayTo` isn't connected                                                     | 3              |
| 300  | `NOT_FOUND`             | The requested file doesn't exist in the shared folder                                           | 3, provisional |
| 301  | `OUTSIDE_SHARED_FOLDER` | The requested path resolves outside the shared folder                                           | 3, provisional |
| 302  | `NO_SHARED_FOLDER`      | The agent has no shared folder configured                                                       | 3, provisional |
| 303  | `INVALID_NAME`          | The offered file name can't be stored on the receiver                                           | 3, provisional |
| 304  | `NO_SPACE`              | The receiver doesn't have enough disk space                                                     | 3, provisional |

### 7.6 Message table

Phase 1 is decided (2026-12-23). Payload fields are provisional until the Phase 1 code exists.

| Type     | Name                  | Direction       | Kind     | Payload                                                                                                    | Answered by                            |
| -------- | --------------------- | --------------- | -------- | ---------------------------------------------------------------------------------------------------------- | -------------------------------------- |
| `0x01` | `Hello`             | agent → server | request  | `u16 version`, `string name`, `string join_key`                                                      | `Welcome`, or `Status` 4, 100, 101 |
| `0x02` | `Welcome`           | server → agent | response | `u16 version`, `u16 ping_interval_s`                                                                   | —                                     |
| `0x03` | `Status`            | any             | response | `u16 code`, `string message`                                                                           | —                                     |
| `0x04` | `Ping`              | either side     | request  | empty                                                                                                      | `PingAck`                            |
| `0x05` | `PingAck`           | either side     | response | empty                                                                                                      | —                                     |
| `0x06` | `Goodbye`           | either side     | no reply | `u16 code`, `string reason`                                                                            | — (the sender then closes)            |
| `0x80` | `IpcHello`          | CLI → agent    | request  | `u16 version`, `string token`                                                                          | `Status` 0, 4, 102                   |
| `0x81` | `AgentInfoRequest`  | CLI → agent    | request  | empty                                                                                                      | `AgentInfoResponse`                  |
| `0x82` | `AgentInfoResponse` | agent → CLI    | response | `u8 state`, `string server`, `string name`, `u16 last_reject_code`, `string last_reject_message` | —                                     |

- **Version.** The frame header has no version field. The protocol version travels once per connection, in `Hello`
  and `IpcHello`; it is 1 for now. A receiver that doesn't support it answers `Status` 4 and
  closes the connection.
- **Ping.** Every `ping_interval_s` seconds (the server sets it in `Welcome`), the agent sends a `Ping`, and the
  server answers with a `PingAck` that carries the same request id. The server drops an agent that has sent
  nothing for three intervals, and the agent reconnects if a `PingAck` doesn't arrive in time. Either side may send
  a `Ping`; in Phase 1 only the agent does. Matching by request id lets the sender measure round-trip time.
- **Goodbye.** This message lets the server's logs tell "agent left" from "connection lost". It expects no reply.
- **`AgentInfoResponse.state`.** 0 = not connected, 1 = connecting, 2 = registered. `last_reject_code` is 0 when no
  rejection has happened.
- **Naming.** The CLI's pair is `AgentInfo*`, not `Status*`, because `Status` is the generic reply.

Numbers reserved for later phases. Their payloads are designed in their phase.

| Phase | Agent ↔ server                                                                                                      | Agent ↔ agent (inside the envelope)                                                                                                                             | CLI ↔ agent                                                    |
| ----- | -------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------- |
| 2     | `0x20` `PeerListRequest`, `0x21` `PeerListResponse`                                                          | —                                                                                                                                                               | `0x84`/`0x85` peers request/response                        |
| 3     | `0x30` `RelayTo`, `0x31` `RelayFrom` (7.4)                                                                   | `0x40` `TransferOffer`, `0x41` `TransferAccept`, `0x42` `Chunk`, `0x43` `TransferComplete`, `0x44` `TransferFailed`; `0x50` `GetRequest` | `0x88` send, `0x89` get, `0x8A` progress, `0x8B` result |
| 4     | —                                                                                                                   | `0x48`+ resume messages                                                                                                                                        | transfers list, cancel                                          |
| 5     | `0x10`+ key exchange                                                                                               | —                                                                                                                                                               | —                                                              |
| 6     | none: the UDP transport has its own packet header **below** frames; it carries frames and adds no message type |                                                                                                                                                                  |                                                                 |

### 7.7 Request ids and closing rules (decided 2026-12-24)

#### Request ids

- The sender of a request picks its id. The response carries **the same id**.
- The message type says whether a frame is a request or a response, so both sides may use the same ids at the same
  time: `Ping` 7 from the agent and `Ping` 7 from the server are two unrelated requests. No odd/even rule is needed.
- Every value is an ordinary id, including 0. A message without a reply (`Goodbye`) also carries an id; its receiver
  ignores it.
- An id is **reused only after its response has arrived**, or after the request has failed (timeout, connection lost).
  There are only 65,536 ids, so a sender counts up, wraps around, and skips ids that are still pending. Otherwise one
  response could belong to two requests.
- An id belongs to one connection. Inside a relay envelope it belongs to the two agents, so an agent keeps its
  pending requests to each peer apart from those to other peers and to the server.

#### Which errors close the connection

| Error | Answer | Then |
|---|---|---|
| `length` above 1 MiB | `Status` 5 (best effort) | close |
| Type not accepted on this connection, or not in its current state | `Status` 3 | close |
| Type not defined, even inside an accepted range | `Status` 1 | close |
| Payload doesn't decode, or has bytes left over after its last field | `Status` 2 | close |
| Protocol version not supported | `Status` 4 | close |

`Status` 5 carries the request id from the rejected frame's header, like any other response. The whole 7-byte header
has arrived by the time `length` is checked, so the id is available even though the payload is never read.

Because unknown types and extra bytes both close the connection, a new message or a new field is **not** compatible
with older programs: any such change needs a new protocol version.

**Inside a relay envelope** these rules don't apply. A bad inner frame never closes the receiver's connection to the
server; otherwise any agent could disconnect any other. The receiver drops the inner frame and answers its sender
with the same `Status` code through the relay. It never answers a bad inner `Status`, so two agents can't keep
sending each other errors.

#### Limits and closing (decided 2026-12-28)

- **Frame deadline:** once the first byte of a frame has arrived, the whole frame must arrive within **30 s**, otherwise
  the receiver closes. There is no deadline between frames: an idle connection is watched by `Ping`/`PingAck`.
- **Send queue:** a connection with more than **4 MiB** waiting to be sent is closed. Phase 3 replaces this with
  backpressure for relayed data.
- **Graceful close:** send the last frame, shut down the sending side, read and discard for up to **2 s** until the
  peer closes, then close. The 2 s cover the whole sequence, including sending the last frame. The two limits above
  skip it and close at once, because that peer has stopped cooperating. Closing right after sending can lose the last frame; [FLOWS.md](FLOWS.md) 2.3 explains why.

### 7.8 Connection start (decided 2026-12-24)

The program that opens a connection sends the **magic value** first: the four bytes `54 41 44 46`, ASCII `TADF`. It
is Tad-FT's signature, and says "this is Tad-FT" before anything else. The first frame follows directly: `Hello`
towards the server, `IpcHello` towards the agent.

- It's sent once per connection, by the opening side only. The other side answers with ordinary frames.
- It isn't a frame: it has no header, and no `length` counts it.
- The receiver checks it before it reads any frame. If the bytes differ, it closes the connection **without a
  `Status`**, because the other side doesn't speak Tad-FT.
- The magic value never changes. The protocol version is in `Hello`/`IpcHello`.

It identifies the protocol and protects nothing: anyone can send four bytes. Access is controlled by the join key and
the IPC token.

Example: the first bytes an agent named `MAC` sends, with join key `k`.

```
54 41 44 46                    magic "TADF"
00 00 0E  01  00  00 01        header: length 14, type 0x01 Hello, no flags, request id 1
00 01                          version 1
00 00 00 03  4D 41 43          name "MAC"
00 00 00 01  6B                join_key "k"
```

### 7.9 Still to decide

For Phase 1:

- [ ] **Timeouts, backoff, IPC file and the rest of the Phase 1 behaviour**: the open proposals in
  [FLOWS.md](FLOWS.md) section 8. P27 changes the payload of `AgentInfoResponse`.

For Phase 3:

- [ ] **Listing a peer's shared files**: messages and limits; see [ARCHITECTURE.md](ARCHITECTURE.md), open
  questions.
- [ ] **Message table**: Phase 1 is in 7.6; later phases have numbers reserved.

## Sources

- HTTP: [RFC 9110](https://www.rfc-editor.org/rfc/rfc9110) (semantics), [RFC 9112](https://www.rfc-editor.org/rfc/rfc9112)
  (HTTP/1.1), [RFC 9113](https://www.rfc-editor.org/rfc/rfc9113) (HTTP/2)
- SSH: [RFC 4250](https://www.rfc-editor.org/rfc/rfc4250), [RFC 4251](https://www.rfc-editor.org/rfc/rfc4251),
  [RFC 4253](https://www.rfc-editor.org/rfc/rfc4253), [RFC 4254](https://www.rfc-editor.org/rfc/rfc4254);
  SFTP: [draft-ietf-secsh-filexfer-02](https://datatracker.ietf.org/doc/html/draft-ietf-secsh-filexfer-02)
- SMB2: Microsoft's [MS-SMB2] specification on learn.microsoft.com ("Server Message Block (SMB) Protocol Versions 2
  and 3")
- To see any of these for real: capture with Wireshark, which decodes all of them field by field (HTTP/2 and SSH only
  show their contents if you give Wireshark the TLS or session keys)
