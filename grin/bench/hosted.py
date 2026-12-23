# Copyright 2026 Timothy Place
"""P8. Run from the checkout with python3 -B -m grin.bench.hosted."""
import asyncio
from contextlib import asynccontextmanager
import csv
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from time import monotonic_ns

from aiohttp import ClientSession, ClientTimeout, web
from yarl import URL
from zeroconf import IPVersion, ServiceInfo, ServiceStateChange
from zeroconf.asyncio import AsyncServiceBrowser, AsyncZeroconf

from grin.hosted.transport import Codec
from grin.hosted.query import Catalogue, Client, Server
from grin.hosted.discovery import advertise, browse

BASE = Path(__file__).resolve().parents[1]
HOST = "127.0.0.1"
SERVICE = "_oscjson._tcp.local."
WINDOW = 2.5
VARIANTS = ("empty", "direct", "grin")
VALUES = (0.0, -6.0)
OUT = csv.writer(sys.stdout, lineterminator="\n")


def encode(data):
    return json.dumps(
        data, separators=(",", ":"), allow_nan=False, sort_keys=True
    ).encode()


def leaf(source):
    # Independent oracle for the known mixer node and this deployment profile.
    return dict(
        FULL_PATH=source["path"],
        TYPE=source["tags"],
        ACCESS=source["access"],
        UNIT=[source["unit"]],
        RANGE=[source["limits"]],
        GRIN=dict(
            ORIGIN=1,
            REVISION="per-target",
            FRAMING="datagram",
            MAX_PACKET=1024,
            VERSION=1,
            DEFAULT=source["default"],
            POLICY=source["policy"],
        ),
    )


@asynccontextmanager
async def server(variant, codec, controls, fields, snapshot, authorize):
    if variant == "grin":
        instance = Server(
            codec,
            controls,
            snapshot,
            authorize,
            name="GRIN P8",
            osc_host=HOST,
            osc_port=9001,
        )
        _, port, *_ = await instance.start(HOST)
        try:
            yield port
        finally:
            await instance.close()
        return

    path = fields["FULL_PATH"]
    cached = {x: encode(dict(fields, VALUE=[x])) for x in VALUES}

    async def fetch(request):
        if not authorize(request):
            raise web.HTTPForbidden()
        value = snapshot()[path]
        body = (
            cached[value] if variant == "empty" else encode(dict(fields, VALUE=[value]))
        )
        return web.Response(
            body=body,
            content_type="application/json",
            headers={"Cache-Control": "no-store"},
        )

    app = web.Application(client_max_size=1024)
    app.router.add_get(path, fetch, allow_head=False)
    runner = web.AppRunner(
        app,
        access_log=None,
        shutdown_timeout=5,
        keepalive_timeout=5,
        max_line_size=2048,
        max_field_size=2048,
    )
    await runner.setup()
    try:
        await web.TCPSite(runner, HOST, 0, backlog=8).start()
        yield runner.addresses[0][1]
    finally:
        await runner.cleanup()


@asynccontextmanager
async def client(variant, codec, port):
    if variant == "grin":
        async with Client(codec, HOST, port) as peer:
            yield peer.get
        return
    base = URL.build(scheme="http", host=HOST, port=port)
    async with ClientSession(
        auto_decompress=False, timeout=ClientTimeout(total=5)
    ) as session:

        async def get(path):
            async with session.get(
                base.with_path(path),
                allow_redirects=False,
                headers={"Accept-Encoding": "identity"},
            ) as response:
                if (
                    response.status != 200
                    or response.content_type != "application/json"
                ):
                    raise RuntimeError("Missing P8 node")
                return json.loads(await response.read())

        yield get


def network():
    return AsyncZeroconf(interfaces=[HOST], ip_version=IPVersion.V4Only)


@asynccontextmanager
async def direct_advertise(name, port):
    local = ServiceInfo(
        SERVICE, f"{name}.{SERVICE}", parsed_addresses=[HOST], port=port
    )
    async with network() as publisher:
        sent = await publisher.async_register_service(local)
        try:
            await sent
            yield local
        finally:
            sent = await publisher.async_unregister_service(local)
            await sent


async def direct_browse(target):
    # A minimal DNS-SD peer interested in only the announced name.
    present = False

    def changed(zeroconf, service_type, name, state_change):
        nonlocal present
        if name == target:
            present = state_change != ServiceStateChange.Removed

    async with network() as listener:
        browser = AsyncServiceBrowser(listener.zeroconf, SERVICE, handlers=[changed])
        try:
            await asyncio.sleep(WINDOW)
            if not present:
                return []
            peer = await listener.async_get_service_info(SERVICE, target, timeout=1000)
            return [peer] if peer and present else []
        finally:
            await browser.async_cancel()


async def discover(variant, trial, port):
    name = "GRIN-P8-" + str(port)
    start = monotonic_ns()
    service = (
        advertise(name, HOST, port)
        if variant == "grin"
        else direct_advertise(name, port)
    )
    async with service as local:
        found = (
            await browse(HOST, duration=WINDOW)
            if variant == "grin"
            else await direct_browse(local.name)
        )
        if not any(
            s.name == local.name and s.port == port and s.parsed_addresses() == [HOST]
            for s in found
        ):
            raise RuntimeError("Missing P8 provider")
        OUT.writerow(
            ["advertise_and_browse", 0, monotonic_ns() - start, variant, trial, ""]
        )


async def measure(codec):
    data = json.loads((BASE / "examples/mixer.json").read_text())
    controls = Catalogue(data, origin=1, revision="per-target", framing="datagram")
    values = {n["path"]: n["default"] for n in data["parameters"]}
    source = next(n for n in data["parameters"] if n["path"] == "/channel/1/gain")
    fields = leaf(source)
    path = source["path"]
    expected = {x: encode(dict(fields, VALUE=[x])) for x in VALUES}

    def authorize(request):
        return True

    def snapshot():
        return values

    for trial in range(len(VARIANTS)):
        # Each implementation runs first, second and third exactly once.
        for variant in VARIANTS[trial:] + VARIANTS[:trial]:
            async with server(
                variant, codec, controls, fields, snapshot, authorize
            ) as port:
                async with client(variant, codec, port) as get:
                    for i in range(101):
                        value = values[path] = VALUES[i % 2]
                        start = monotonic_ns()
                        item = await get(path)
                        duration = monotonic_ns() - start
                        if (
                            encode(item) != expected[value]
                            or controls.compatibility(path, item) != "compatible"
                        ):
                            raise RuntimeError("Unexpected snapshot")
                        OUT.writerow(
                            ["http", i, duration, variant, trial, len(expected[value])]
                        )
                # Verify the raw response bodies separately, outside the timed interval.
                async with ClientSession() as peer:
                    for value in VALUES:
                        values[path] = value
                        async with peer.get(f"http://{HOST}:{port}{path}") as response:
                            if (
                                response.status != 200
                                or await response.read() != expected[value]
                            ):
                                raise RuntimeError("Different HTTP response")
                if variant != "empty":
                    await discover(variant, trial, port)
            sys.stdout.flush()


if __name__ == "__main__":
    OUT.writerow(
        ["operation", "request", "elapsed_ns", "variant", "trial", "response_bytes"]
    )
    with tempfile.TemporaryDirectory() as d:
        image = Path(d) / "grin.so"
        subprocess.run(
            [
                "g++",
                "-std=c++17",
                "-fno-exceptions",
                "-fno-rtti",
                "-Os",
                "-shared",
                "-fPIC",
                "-Iinclude",
                "capi/grin.cpp",
                "src/osc.cpp",
                "-o",
                image,
            ],
            cwd=BASE,
            check=True,
        )
        asyncio.run(measure(Codec(image)))
