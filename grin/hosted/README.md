<!-- Copyright 2026 Timothy Place -->

# Hosted GRIN transport and OSCQuery

These optional Python 3.11+ adapters share a single asyncio event loop. The
portable library has no Python dependency. The transport adapter loads a
caller-selected shared library containing the version 1 C API. The tests
build that library from the local sources in a temporary directory.

Run on Linux with GCC, IPv4 and IPv6 loopback, and multicast enabled.

```sh
python3 -m venv /tmp/grin-host
/tmp/grin-host/bin/python -m pip install -r grin/hosted/test-requirements.txt
NO_PROXY=127.0.0.1,::1 /tmp/grin-host/bin/python -B -m unittest -v grin.hosted.test_hosted
```

The suite uses two separate DNS-SD participants on the loopback interface.
It checks both directions against python-oscquery 0.4.0, including its
text/json response media type. An independent WebSocket client tests LISTEN
and IGNORE. The TCP cases split and join frames, cancel a stalled sender,
exhaust a one-client server, submit an invalid prefix and reconnect.
The UDP cases include a valid maximum packet with one additional byte.
Broadcast socket configuration and IPv4 multicast membership are exercised.
No external LAN, physical radio or authenticated deployment is assumed.

## Transport

Use `transport.Codec(path)` once per library. Pass that codec to
`Datagram(codec, local_ip, port)`, `await Stream.connect(codec, ip, port)`
or `Listener(codec, handler)`. Start the listener with
`await listener.start(local_ip, port)`. Its handler receives a new Stream
for each admitted connection. Allocate a new session generation there.
The handler owns its own operation budget and must yield between batches.
TLS arguments pass through to asyncio. Validate the authenticated identity
and operation separately before invoking any application action. A socket
address supplies routing information only.

Call `await link.send(packet)` for TCP or supply a destination tuple as the
second argument for UDP. The immutable bytes remain owned by the coroutine
until completion, failure or cancellation. Busy rejects a second simultaneous
operation in the same direction. Local completion means the transport took
the data. It gives no evidence of remote execution. A cancelled or partially
read stream is aborted. Use a new connection to resume. The four-byte
network-order length must be positive, aligned and at most 1,024. The C API
validates each complete packet, including bundles. A malformed packet raises
ValueError. Close streams and listeners with await. Cancel and join pending
datagram operations before closing the socket synchronously. Supply UDP
deadlines with asyncio.timeout. The arrival timestamp records monotonic
nanoseconds at application receipt of the last byte.

Call `group(address, interface)` on a multicast socket. Select the interface
using an IPv4 address or IPv6 index. Leave via `join=False`. IPv4 broadcast
and address reuse require explicit constructor options.

## Query

The [OSCQuery proposal](https://github.com/Vidvox/OSCQueryProposal) adapter
supports one fixed, flat set of float controls presented as a nested tree.
Build a Catalogue from [the exported fixture](../examples/mixer.json), index
origin, revision convention and OSC framing. Only URL-safe literal components
are supported. Provide Server a synchronous snapshot callback returning a
path-to-number mapping, and a mandatory authorization predicate returning exactly True for the
whole catalogue. Scope separate servers to separate disclosure policies.
Validate credentials and browser origins in that predicate. Supply a TLS
context or use a protected link. No raw UDP identity or authentication is
implied. Restrict accepted HTTP connections and handshake rates at deployment.
The application bounds WebSocket subscribers, watches, retained messages,
response bytes and write time. The HTTP stack owns sockets and header parsing.

Use `await server.start(host, port)` and `await server.close()`. Call
`server.publish(packet)` once per accepted, concrete method message after
authorization and range checks. Resolve patterns and unpack bundles before
publication. LISTEN streams exact method traffic. Local state edits need a
separate state watch. A full subscriber queue disconnects the lagging client
and increments overflow. Reconnect and listen again after any disconnect.

Use Client as an async context manager with an explicitly approved IP and
port. Call get with a path and optional attribute name. A 204 returns None.
Use `async with client.listen(path) as receive` and `await receive()` for
one binary OSC message. HTTP and WebSocket redirects are rejected. A custom
GRIN attribute records policy, default, origin, revision, framing, packet
capacity and version. Catalogue.compatibility requires a writable local
declaration and exact metadata including these fields. Missing fields are
indeterminate. Neither agreement nor discovery grants access. Reject any
automatic write unless compatible and separately authorized.

The optional discovery module selects a specific local interface.
Use `async with advertise(name, interface, port)` and
`await browse(interface)` for a limited snapshot of _oscjson._tcp.local.
Treat results as untrusted candidates. No automatic connection, cross-subnet
relay, long-lived cache or application state synchronization is included.
