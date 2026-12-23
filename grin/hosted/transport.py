# Copyright 2026 Timothy Place
"""Optional asyncio transports. Supply one GRIN C ABI image and one event loop."""

import asyncio
import ctypes as c
from dataclasses import dataclass
from ipaddress import ip_address
import socket
import struct
from time import monotonic_ns

MAX_PACKET = 1024


class _Span(c.Structure):
    _fields_ = [("data", c.c_void_p), ("size", c.c_size_t)]


class _Message(c.Structure):
    _fields_ = [(k, _Span) for k in ("path", "tags", "payload")]


class Codec:
    """Validate packets through the portable implementation, never a second decoder."""

    def __init__(self, library):
        self.lib = c.CDLL(str(library))
        self.lib.grin_validate_v1.argtypes = [_Span]
        self.lib.grin_validate_v1.restype = c.c_uint32
        self.lib.grin_decode_v1.argtypes = [_Span, c.POINTER(_Message)]
        self.lib.grin_decode_v1.restype = c.c_uint32

    @staticmethod
    def _span(packet):
        if not isinstance(packet, bytes) or not 0 < len(packet) <= MAX_PACKET:
            raise ValueError("Expected an immutable packet within the v1 limit")
        return _Span(c.cast(c.c_char_p(packet), c.c_void_p), len(packet))

    def validate(self, packet):
        if self.lib.grin_validate_v1(self._span(packet)):
            raise ValueError("Invalid packet")

    def method(self, packet):
        message = _Message()
        if self.lib.grin_decode_v1(self._span(packet), c.byref(message)):
            raise ValueError("Expected one OSC message")
        return tuple(
            c.string_at(field.data, field.size).decode("ascii")
            for field in (message.path, message.tags)
        )


@dataclass(frozen=True)
class Arrival:
    packet: bytes
    peer: tuple
    received_ns: int


class Busy(Exception):
    """No ownership transfer. The application may retry once capacity is available."""


class Datagram:
    """Owns one bound socket. One send and one receive may run concurrently."""

    def __init__(self, codec, host, port=0, *, broadcast=False, reuse=False):
        self.codec = codec
        self.reading = self.writing = False
        self.v6 = ip_address(host).version == 6
        self.socket = s = socket.socket(
            socket.AF_INET6 if self.v6 else socket.AF_INET, socket.SOCK_DGRAM
        )
        try:
            s.setblocking(False)
            if self.v6:
                s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
            if reuse:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            if broadcast:
                if self.v6:
                    raise ValueError("IPv4 broadcast only")
                s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            s.bind((host, port))
        except BaseException:
            s.close()
            raise

    def group(self, address, interface, *, join=True):
        """Pass a v4 local address or a v6 interface index. Bound socket owns membership."""
        group = ip_address(address)
        if not group.is_multicast or (group.version == 6) != self.v6:
            raise ValueError("Expected multicast group matching the socket family")
        s = self.socket
        if self.v6:
            index = struct.pack("@I", interface)
            s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_MULTICAST_IF, index)
            option = socket.IPV6_JOIN_GROUP if join else socket.IPV6_LEAVE_GROUP
            s.setsockopt(socket.IPPROTO_IPV6, option, group.packed + index)
        else:
            local = socket.inet_pton(socket.AF_INET, interface)
            s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, local)
            option = socket.IP_ADD_MEMBERSHIP if join else socket.IP_DROP_MEMBERSHIP
            s.setsockopt(socket.IPPROTO_IP, option, group.packed + local)

    async def receive(self):
        if self.reading:
            raise Busy()
        self.reading = True
        try:
            # A single overflow byte distinguishes a truncated prefix from a valid maximum.
            packet, peer = await asyncio.get_running_loop().sock_recvfrom(
                self.socket, MAX_PACKET + 1
            )
            stamp = monotonic_ns()
            self.codec.validate(packet)
            return Arrival(packet, peer, stamp)
        finally:
            self.reading = False

    async def send(self, packet, peer):
        if self.writing:
            raise Busy()
        self.codec.validate(packet)
        if (ip_address(peer[0]).version == 6) != self.v6:
            raise ValueError("Destination family mismatch")
        self.writing = True
        try:
            n = await asyncio.get_running_loop().sock_sendto(self.socket, packet, peer)
            if n != len(packet):
                raise OSError("Short datagram")
        finally:
            self.writing = False

    def close(self):
        self.socket.close()


class Malformed(ValueError):
    """Peer supplied an invalid frame. The corresponding connection is closed."""


class Stream:
    """One in-flight write. Abort the connection on partial read, cancellation or timeout."""

    def __init__(self, codec, reader, writer, timeout):
        self.codec, self.reader, self.writer, self.timeout = (
            codec,
            reader,
            writer,
            timeout,
        )
        writer.transport.set_write_buffer_limits(high=2 * MAX_PACKET, low=MAX_PACKET)
        self.reading = self.writing = False
        self.peer = writer.get_extra_info("peername")

    @classmethod
    async def connect(cls, codec, host, port, *, timeout=5, **tls):
        ip_address(host)
        async with asyncio.timeout(timeout):
            reader, writer = await asyncio.open_connection(
                host, port, limit=MAX_PACKET + 4, **tls
            )
        return cls(codec, reader, writer, timeout)

    async def receive(self):
        if self.reading:
            raise Busy()
        if self.writer.is_closing():
            raise ConnectionError("Closed stream")
        self.reading = True
        try:
            async with asyncio.timeout(self.timeout):
                (n,) = struct.unpack(">I", await self.reader.readexactly(4))
                if not 0 < n <= MAX_PACKET or n % 4:
                    raise Malformed("Invalid length")
                packet = await self.reader.readexactly(n)
                stamp = monotonic_ns()
                try:
                    self.codec.validate(packet)
                except ValueError as error:
                    raise Malformed("Invalid stream packet") from error
                return Arrival(packet, self.peer, stamp)
        except BaseException:
            self.writer.transport.abort()
            raise
        finally:
            self.reading = False

    async def send(self, packet):
        if self.writing:
            raise Busy()
        if self.writer.is_closing():
            raise ConnectionError("Closed stream")
        self.codec.validate(packet)
        self.writing = True
        try:
            async with asyncio.timeout(self.timeout):
                self.writer.write(struct.pack(">I", len(packet)) + packet)
                await self.writer.drain()
        except BaseException:
            self.writer.transport.abort()
            raise
        finally:
            self.writing = False

    async def close(self):
        self.writer.close()
        try:
            async with asyncio.timeout(self.timeout):
                await self.writer.wait_closed()
        except (OSError, TimeoutError):
            self.writer.transport.abort()


class Listener:
    """Pass an async handler per connection. Each invocation starts a new generation."""

    def __init__(self, codec, handler, *, capacity=8, timeout=5):
        if capacity <= 0 or timeout <= 0:
            raise ValueError("Invalid listener limits")
        self.codec, self.handler = codec, handler
        self.capacity, self.timeout = capacity, timeout
        self.connections = set()
        self.server = None
        self.closing = False

    async def start(self, host, port=0, **tls):
        ip_address(host)
        if self.server is not None or self.closing:
            raise RuntimeError("Listener already used")
        self.server = await asyncio.start_server(
            self._accept, host, port, limit=MAX_PACKET + 4, backlog=self.capacity, **tls
        )
        return self.server.sockets[0].getsockname()

    def _accept(self, reader, writer):
        if self.closing or len(self.connections) >= self.capacity:
            writer.transport.abort()
            return
        stream = Stream(self.codec, reader, writer, self.timeout)
        task = asyncio.create_task(self._serve(stream))
        self.connections.add(task)

        def done(job):
            writer.close()
            self.connections.discard(job)

        task.add_done_callback(done)

    async def _serve(self, stream):
        try:
            await self.handler(stream)
        except (asyncio.IncompleteReadError, ConnectionError, TimeoutError, Malformed):
            pass
        finally:
            await stream.close()

    async def close(self):
        self.closing = True
        if self.server is not None:
            self.server.close()
            jobs = tuple(self.connections)
            for job in jobs:
                job.cancel()
            await asyncio.gather(*jobs, return_exceptions=True)
            await self.server.wait_closed()
