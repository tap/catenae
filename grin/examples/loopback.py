# Copyright 2026 Timothy Place
"""A loopback-only controller, bridge and simulated device. No external services."""
import argparse
import asyncio
import ctypes as c
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile

HOST = "127.0.0.1"
GAIN = "/channel/1/gain"
PAN = "/channel/1/pan"


def string(s):
    b = s.encode("ascii") + b"\x00"
    return b + bytes(-len(b) % 4)


def set_float(path, value):
    return string(path) + string(",f") + struct.pack(">f", value)


def get(path, serial):
    return (
        string("/grin/get") + string(",is") + struct.pack(">i", serial) + string(path)
    )


def response(path, serial, revision, value):
    return (
        string("/grin/value")
        + string(",isif")
        + struct.pack(">i", serial)
        + string(path)
        + struct.pack(">if", revision, value)
    )


class Device:
    def __init__(self, library):
        self.lib = lib = c.CDLL(str(library))
        ptr, size, u, fp = c.c_void_p, c.c_size_t, c.c_uint, c.POINTER(c.c_float)
        lib.grin_demo_size.restype = size
        lib.grin_demo_init.argtypes = [ptr]
        lib.grin_demo_init.restype = None
        lib.grin_demo_exchange.argtypes = [ptr, ptr, size, ptr, size]
        lib.grin_demo_exchange.restype = size
        lib.grin_demo_control.argtypes = [
            ptr,
            u,
            c.POINTER(ptr),
            fp,
            fp,
            fp,
            c.POINTER(u),
        ]
        self.state = (c.c_uint64 * ((lib.grin_demo_size() + 7) // 8))()
        lib.grin_demo_init(self.state)
        lib.grin_demo_connect.argtypes = [ptr]
        lib.grin_demo_connect.restype = None
        lib.grin_demo_unit.argtypes = [u]
        lib.grin_demo_unit.restype = c.c_char_p
        self.connected = False

    def nodes(self):
        result = {}
        i = 0
        while True:
            path, lo, hi, current, revision = (
                c.c_void_p(),
                c.c_float(),
                c.c_float(),
                c.c_float(),
                c.c_uint(),
            )
            n = self.lib.grin_demo_control(
                self.state,
                i,
                c.byref(path),
                c.byref(lo),
                c.byref(hi),
                c.byref(current),
                c.byref(revision),
            )
            if not n:
                return result
            key = c.string_at(path, n).decode("ascii")
            result[key] = dict(
                FULL_PATH=key,
                TYPE="f",
                ACCESS=3,
                VALUE=[current.value],
                UNIT=[self.lib.grin_demo_unit(i).decode("ascii")],
                RANGE=[dict(MIN=lo.value, MAX=hi.value)],
            )
            i += 1

    def export(self):
        # Export from a freshly initialized device before accepting commands.
        methods = []
        for path, node in sorted(self.nodes().items()):
            methods.append(
                dict(
                    path=path,
                    tags=node["TYPE"],
                    unit=node["UNIT"][0],
                    default=node["VALUE"][0],
                    limits=node["RANGE"][0],
                    access=node["ACCESS"],
                    policy="reject",
                )
            )
        return {"version": 1, "parameters": methods}

    def exchange(self, packet):
        if not 0 < len(packet) <= 1024:
            return b""
        result = c.create_string_buffer(1024)
        n = self.lib.grin_demo_exchange(self.state, packet, len(packet), result, 1024)
        return result.raw[:n]


async def close(writer):
    writer.close()
    await writer.wait_closed()


async def stream(reader, writer, device):
    if device.connected:
        await close(writer)
        return
    device.connected = True
    device.lib.grin_demo_connect(device.state)
    try:
        while True:
            (n,) = struct.unpack(">I", await reader.readexactly(4))
            if not 0 < n <= 1024 or n % 4:
                return
            answer = device.exchange(await reader.readexactly(n))
            if not answer:
                return
            writer.write(struct.pack(">I", len(answer)) + answer)
            await writer.drain()
    except (asyncio.IncompleteReadError, ConnectionError):
        pass
    finally:
        device.connected = False
        await close(writer)


async def describe(reader, writer, device, port):
    try:
        head = await reader.readuntil(b"\r\n\r\n")
        parts = head.split(b"\r\n", 1)[0].split()
        if len(parts) != 3 or parts[0] != b"GET" or not parts[1].isascii():
            return
        url = parts[1].decode("ascii")
        path, _, attribute = url.partition("?")
        if attribute == "HOST_INFO":
            result = dict(
                NAME="GRIN loopback",
                OSC_IP=HOST,
                OSC_PORT=port,
                OSC_TRANSPORT="UDP",
                EXTENSIONS=dict(VALUE=True, RANGE=True, ACCESS=True, UNIT=True),
            )
        else:
            tree = {"FULL_PATH": "/", "CONTENTS": {}}
            for key, leaf in device.nodes().items():
                branch = tree
                prefix = ""
                for component in key.split("/")[1:]:
                    prefix += "/" + component
                    branch = branch["CONTENTS"].setdefault(
                        component,
                        (
                            leaf
                            if key == prefix
                            else {"FULL_PATH": prefix, "CONTENTS": {}}
                        ),
                    )
            result = tree
            if path != "/":
                for component in path.split("/")[1:]:
                    result = result.get("CONTENTS", {}).get(component)
                    if result is None:
                        break
            if result and attribute:
                result = {attribute: result[attribute]} if attribute in result else None
        status = "200 OK" if result else "404 Not Found"
        body = json.dumps(result, sort_keys=True).encode()
        writer.write(
            (
                f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\n"
                f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n"
            ).encode()
            + body
        )
        await writer.drain()
    finally:
        await close(writer)


async def http(port, path):
    reader, writer = await asyncio.open_connection(HOST, port)
    try:
        writer.write(f"GET {path} HTTP/1.1\r\nHost: localhost\r\n\r\n".encode())
        await writer.drain()
        head, body = (await reader.read()).split(b"\r\n\r\n")
        assert b"200 OK" in head
        return json.loads(body)
    finally:
        await close(writer)


async def exercise(device, family):
    loop = asyncio.get_running_loop()
    with socket.socket(family, socket.SOCK_DGRAM) as server, socket.socket(
        family, socket.SOCK_DGRAM
    ) as client:
        server.setblocking(False)
        client.setblocking(False)
        server.bind((HOST, 0))
        client.bind((HOST, 0))
        port = server.getsockname()[1]

        async def datagram(payload):
            await loop.sock_sendto(client, payload, (HOST, port))
            data, peer = await loop.sock_recvfrom(server, 1025)
            assert peer == client.getsockname()
            answer = device.exchange(data)
            assert answer
            await loop.sock_sendto(server, answer, peer)
            reply, origin = await loop.sock_recvfrom(client, 1025)
            assert origin == server.getsockname()
            return reply

        tcp = await asyncio.start_server(lambda r, w: stream(r, w, device), HOST, 0)
        web = await asyncio.start_server(
            lambda r, w: describe(r, w, device, port), HOST, 0, limit=4096
        )
        async with tcp, web:
            web_port = web.sockets[0].getsockname()[1]
            assert (await http(web_port, "/?HOST_INFO"))["OSC_PORT"] == port
            assert (await http(web_port, GAIN))["RANGE"] == [{"MIN": -96, "MAX": 12}]
            assert (await http(web_port, "/"))["CONTENTS"]["channel"]["CONTENTS"]["1"][
                "CONTENTS"
            ]["gain"]["UNIT"] == ["dB"]
            command = set_float(GAIN, -6)
            assert await datagram(command) == command
            assert (await http(web_port, GAIN + "?VALUE")) == {"VALUE": [-6]}
            # -3 is valid for gain, invalid for pan. Neither target can change.
            assert not device.exchange(set_float("/channel/1/*", -3))
            assert device.nodes()[GAIN]["VALUE"] == [-6]
            assert device.nodes()[PAN]["VALUE"] == [0]
            # Simulate a physical encoder and reconnect a remote twice.
            assert device.exchange(set_float(GAIN, -9))
            for serial in (8, 8):
                r, w = await asyncio.open_connection(
                    HOST, tcp.sockets[0].getsockname()[1]
                )
                try:
                    query = get(GAIN, serial)
                    frame = struct.pack(">I", len(query)) + query
                    w.write(frame[:2])
                    await w.drain()
                    w.write(frame[2:])
                    await w.drain()
                    (n,) = struct.unpack(">I", await r.readexactly(4))
                    assert await r.readexactly(n) == response(GAIN, serial, 2, -9)
                finally:
                    await close(w)
                while device.connected:
                    await asyncio.sleep(0)
            r, w = await asyncio.open_connection(HOST, tcp.sockets[0].getsockname()[1])
            try:

                async def rpc(packet):
                    w.write(struct.pack(">I", len(packet)) + packet)
                    await w.drain()
                    (n,) = struct.unpack(">I", await r.readexactly(4))
                    return await r.readexactly(n)

                change = (
                    string("/grin/set")
                    + string(",isf")
                    + struct.pack(">i", 1)
                    + string(GAIN)
                    + struct.pack(">f", -12)
                )
                await rpc(change)  # Lose the reply before the controller receives it.
                expected = (
                    string("/grin/accepted")
                    + string(",isif")
                    + struct.pack(">i", 1)
                    + string(GAIN)
                    + struct.pack(">if", 3, -12)
                )
                assert await rpc(change) == expected
                assert await rpc(get(GAIN, 2)) == response(GAIN, 2, 3, -12)
                assert (await http(web_port, GAIN + "?VALUE")) == {"VALUE": [-12]}
            finally:
                await close(w)
            print(
                "GRIN loopback passed: HTTP metadata and value, UDP, SLIP, atomic fan-out, TCP reconnect"
            )


def main():
    global HOST
    parser = argparse.ArgumentParser()
    parser.add_argument("--export", type=Path)
    options = parser.parse_args()
    if not __debug__:
        raise RuntimeError("This executable contract requires assertions")
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as d:
        so = Path(d) / "mixer.so"
        subprocess.run(
            [
                os.getenv("CXX", "g++"),
                "-std=c++17",
                "-fno-exceptions",
                "-fno-rtti",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-O2",
                "-fPIC",
                "-shared",
                "-Iinclude",
                *sorted(Path(root / "src").glob("*.cpp")),
                "examples/mixer.cpp",
                "-o",
                so,
            ],
            cwd=root,
            check=True,
        )
        if options.export:
            document = Device(so).export()
            options.export.write_text(
                json.dumps(document, indent=2, sort_keys=True, allow_nan=False) + "\n",
                encoding="ascii",
            )
        for HOST, family in (("127.0.0.1", socket.AF_INET), ("::1", socket.AF_INET6)):
            asyncio.run(asyncio.wait_for(exercise(Device(so), family), timeout=10))


if __name__ == "__main__":
    main()
