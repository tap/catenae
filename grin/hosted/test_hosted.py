# Copyright 2026 Timothy Place
"""Run from the Catenae root with python -B -m unittest grin.hosted.test_hosted."""
import asyncio
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
from threading import Thread
import unittest
from unittest.mock import AsyncMock

from pythonosc.osc_message_builder import OscMessageBuilder
from pythonoscquery.osc_query_client import OSCQueryClient
from websockets.asyncio.client import connect
from pythonoscquery.osc_query_service import OSCQueryHTTPHandler, OSCQueryHTTPServer
from pythonoscquery.shared.osc_address_space import OSCAddressSpace
from pythonoscquery.shared.osc_host_info import OSCHostInfo

from .transport import Busy, Codec, Datagram, Listener, Stream
from .query import Catalogue, Client, Server
from .discovery import advertise, browse

BASE = Path(__file__).resolve().parents[1]
HOST = "127.0.0.1"
GAIN = "/channel/1/gain"
PAN = "/channel/1/pan"


def message(path, value):
    builder = OscMessageBuilder(address=path)
    builder.add_arg(value)
    return builder.build().dgram


PACKET = message(GAIN, -6.0)
FRAME = struct.pack(">I", len(PACKET)) + PACKET


class Hosted(unittest.IsolatedAsyncioTestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / "grin.so"
        subprocess.run(
            [
                os.getenv("CXX", "g++"),
                "-std=c++17",
                "-shared",
                "-fPIC",
                "-fno-rtti",
                "-fno-exceptions",
                "-Iinclude",
                "src/osc.cpp",
                "capi/grin.cpp",
                "-o",
                library,
            ],
            cwd=BASE,
            check=True,
        )
        cls.codec = Codec(library)

    async def asyncSetUp(self):
        self.values = {GAIN: -6.0, PAN: 0.0}
        self.catalogue = Catalogue(
            json.loads((BASE / "examples/mixer.json").read_text()),
            origin=1,
            revision="per-target",
            framing="datagram",
        )

    async def server(self, host=HOST, allowed=lambda request: True, **limits):
        query = Server(
            self.codec,
            self.catalogue,
            lambda: self.values,
            allowed,
            name="GRIN",
            osc_host=host,
            osc_port=9001,
            **limits,
        )
        self.addAsyncCleanup(query.close)
        _, port, *_ = await query.start(host)
        return query, port

    async def until(self, predicate):
        async with asyncio.timeout(2):
            while not predicate():
                await asyncio.sleep(0.005)

    async def test_udp(self):
        for host in (HOST, "::1"):
            client = Datagram(self.codec, host)
            self.addCleanup(client.close)
            server = Datagram(self.codec, host)
            self.addCleanup(server.close)
            target = server.socket.getsockname()
            await client.send(PACKET, target)
            arrival = await asyncio.wait_for(server.receive(), 1)
            self.assertEqual(arrival.peer, client.socket.getsockname())
            self.assertEqual(arrival.packet, PACKET)
            self.assertGreater(arrival.received_ns, 0)
            # A valid 1,024-byte packet followed by one forbidden byte.
            packet = message("/a", bytes(1012))
            self.assertEqual(len(packet), 1024)
            self.codec.validate(packet)
            client.socket.sendto(packet + b"x", target)
            with self.assertRaises(ValueError):
                await asyncio.wait_for(server.receive(), 1)
            with self.assertRaises(ValueError):
                await client.send(b"bad!", target)

    async def test_igmp(self):
        link = Datagram(self.codec, HOST, broadcast=True)
        self.addCleanup(link.close)
        link.group("239.255.42.1", HOST)
        link.group("239.255.42.1", HOST, join=False)
        with self.assertRaises(ValueError):
            link.group(HOST, HOST)
        self.assertEqual(
            link.socket.getsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST), 1
        )

    async def test_stream(self):
        for host in (HOST, "::1"):

            async def echo(link):
                try:
                    while True:
                        item = await link.receive()
                        await link.send(item.packet)
                except ValueError:
                    return

            server = Listener(self.codec, echo, capacity=1, timeout=2)
            self.addAsyncCleanup(server.close)
            _, port, *_ = await server.start(host)
            for _ in range(4):
                client = await Stream.connect(self.codec, host, port, timeout=1)
                self.addAsyncCleanup(client.close)
                client.writer.write(FRAME[:2])
                await client.writer.drain()
                client.writer.write(FRAME[2:] + FRAME)
                for _ in range(2):
                    self.assertEqual((await client.receive()).packet, PACKET)
                blocked = asyncio.Event()
                client.writer.drain = AsyncMock(side_effect=blocked.wait)
                task = asyncio.create_task(client.send(PACKET))
                await self.until(lambda: client.writing)
                with self.assertRaises(Busy):
                    await client.send(PACKET)
                blocked.set()
                await task
                self.assertFalse(client.writing)
                self.assertEqual((await client.receive()).packet, PACKET)
                other = await Stream.connect(self.codec, host, port, timeout=1)
                with self.assertRaises((asyncio.IncompleteReadError, ConnectionError)):
                    await other.receive()
                await other.close()
                client.writer.write(struct.pack(">I", 1028) + FRAME)
                with self.assertRaises((asyncio.IncompleteReadError, ConnectionError)):
                    await client.receive()
                await client.close()
                await self.until(lambda: not server.connections)

    async def test_cancel(self):
        async def stalled(link):
            await link.receive()
            await link.receive()

        server = Listener(self.codec, stalled, capacity=1, timeout=1)
        self.addAsyncCleanup(server.close)
        _, port = await server.start(HOST)
        link = await Stream.connect(self.codec, HOST, port)
        self.addAsyncCleanup(link.close)
        link.writer.drain = AsyncMock(side_effect=asyncio.Event().wait)
        task = asyncio.create_task(link.send(PACKET))
        await self.until(lambda: link.writing)
        task.cancel()
        with self.assertRaises(asyncio.CancelledError):
            await task
        self.assertFalse(link.writing)
        with self.assertRaises(ConnectionError):
            await link.send(PACKET)

    async def test_query(self):
        for host in (HOST, "::1"):
            query, port = await self.server(host)
            async with Client(self.codec, host, port) as client:
                self.assertEqual(
                    (await client.get(attribute="HOST_INFO"))["OSC_PORT"], 9001
                )
                self.assertEqual(
                    (await client.get("/channel"))["CONTENTS"]["1"]["FULL_PATH"],
                    "/channel/1",
                )
                self.assertIsNone(await client.get(GAIN, "DESCRIPTION"))
                with self.assertRaisesRegex(ValueError, "404"):
                    await client.get("/missing")
                self.assertEqual(await client.get(GAIN, "VALUE"), {"VALUE": [-6]})
                remote = await client.get(GAIN)
                self.assertEqual(
                    self.catalogue.compatibility(GAIN, remote), "compatible"
                )
                remote["GRIN"]["DEFAULT"] = -1
                self.assertEqual(
                    self.catalogue.compatibility(GAIN, remote), "incompatible"
                )
                remote.pop("GRIN")
                self.assertEqual(
                    self.catalogue.compatibility(GAIN, remote), "indeterminate"
                )
                for _ in range(2):
                    async with client.listen(GAIN) as receive:
                        await self.until(
                            lambda: any(
                                GAIN in paths for paths, _ in query.subscribers.values()
                            )
                        )
                        query.publish(message(PAN, 0.0))
                        query.publish(PACKET)
                        self.assertEqual(await receive(), PACKET)
                    await self.until(lambda: not query.subscribers)
            await query.close()

    async def test_independent_clients(self):
        query, port = await self.server()
        async with advertise("GRIN-loopback-" + str(port), HOST, port) as info:
            candidates = await browse(HOST, duration=2.5)
            found = next(s for s in candidates if s.name == info.name)
            self.assertEqual(found.port, port)
            self.assertEqual(found.parsed_addresses(), [HOST])
            client = OSCQueryClient(found)
            host = await asyncio.to_thread(client.get_host_info)
            self.assertEqual(host.osc_port, 9001)
            self.assertIsNotNone(await asyncio.to_thread(client.query_node, GAIN))
            self.assertEqual(client.last_json["VALUE"], [-6])
        async with connect(f"ws://{HOST}:{port}/", proxy=None) as ws:
            await ws.send(json.dumps(dict(COMMAND="LISTEN", DATA=GAIN)))
            await self.until(
                lambda: any(GAIN in paths for paths, _ in query.subscribers.values())
            )
            query.publish(PACKET)
            self.assertEqual(await asyncio.wait_for(ws.recv(), 1), PACKET)
            await ws.send(json.dumps(dict(COMMAND="IGNORE", DATA=GAIN)))
            await self.until(
                lambda: not any(
                    GAIN in paths for paths, _ in query.subscribers.values()
                )
            )
            query.publish(PACKET)
            await ws.send(json.dumps(dict(COMMAND="LISTEN", DATA=PAN)))
            await self.until(
                lambda: any(PAN in paths for paths, _ in query.subscribers.values())
            )
            pan = message(PAN, 0.5)
            query.publish(pan)
            self.assertEqual(await asyncio.wait_for(ws.recv(), 1), pan)

    async def test_independent_server(self):
        peer = OSCQueryHTTPServer(
            OSCAddressSpace(),
            OSCHostInfo("Other", {}),
            (HOST, 0),
            OSCQueryHTTPHandler,
            bind_and_activate=True,
        )
        worker = Thread(target=peer.serve_forever)
        worker.start()
        try:
            async with Client(self.codec, HOST, peer.server_port) as client:
                self.assertEqual(
                    (await client.get(attribute="HOST_INFO"))["NAME"], "Other"
                )
                self.assertEqual((await client.get())["FULL_PATH"], "/")
        finally:
            await asyncio.to_thread(peer.shutdown)
            worker.join()
            peer.server_close()

    async def test_overload(self):
        query, port = await self.server(queue=1, clients=1)
        async with connect(f"ws://{HOST}:{port}/", proxy=None) as ws:
            await ws.send(json.dumps(dict(COMMAND="LISTEN", DATA=GAIN)))
            await self.until(
                lambda: any(GAIN in paths for paths, _ in query.subscribers.values())
            )
            query.publish(PACKET)
            query.publish(PACKET)
            self.assertEqual(query.overflow, 1)
            await asyncio.wait_for(ws.wait_closed(), 2)
        await self.until(lambda: not query.subscribers)

    async def test_predicates(self):
        async def asynchronous(request):
            return False

        with self.assertRaises(TypeError):
            await self.server(allowed=asynchronous)
        for predicate in (lambda req: 1, lambda req: asynchronous(req)):
            _, port = await self.server(allowed=predicate)
            async with Client(self.codec, HOST, port) as client:
                with self.assertRaisesRegex(ValueError, "403"):
                    await client.get(GAIN, "VALUE")

    async def test_denied(self):
        _, port = await self.server(allowed=lambda req: False)
        async with Client(self.codec, HOST, port) as client:
            with self.assertRaisesRegex(ValueError, "403"):
                await client.get(GAIN, "VALUE")
