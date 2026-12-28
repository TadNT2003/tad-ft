## 1. Tad-FT protocol

Answer for each questions:

1. Connection start: like SSH - version and key exchange (will be needed for authentication and encryption phase)
2. Frame layout: length field not counting header. Maximum size is fixed at 1MiB which needs 21 bits ~ 2.5 bytes, therefore going for `u24` length for a more compact protocol frame.
3. Universal headers will include (a specific message header will be included in its payload):
   * Type: `u8` - will be like SSH's message number or HTTP's message type
   * Flags: `u8` - mostly for reserved bits or specific message configs
   * Request ID: `u16`- an ID is reused only after its response has arrived
4. List of message types
5. Follow HTTP odd/even rule for request ID: original request from client will be diffrent from server relayed request to another client with included original id.
6. Error: a `STATUS` type for response to a request
7. Unknown type: a `STATUS` type with status code for it
8. Byte order: Ofcouse big endian
9. Message table:

## 2. Apps overview

### `tadftd`- The client agent

The advanced mirror of `client.py` from my computer network assignment. This is where the main processer of CLI live. It will:

* Register to the server on the first time it startup. Require a server configuration (IP/hostname/domain + join key).
* Push its file onto the target clients (relay by server) - by CLI
* Receive file transfered by another client - result of the previous job
* Get status of its peers, including connection and shared files - by CLI
* Automatically heartbeat to server, including its status, in an intervals
* Fetch a file from a peer's shared folder - by CLI
* Send file when receive fetch request from another peer - result of the previous job
* Agent management jobs - by CLI
* More detail for later

### `tadft-server`- The server that relay any P2P connection

The one selfhost server to manage its clients and relay any P2P connection between them.
