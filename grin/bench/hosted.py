# Copyright 2026 Timothy Place
"""P8. Run from the checkout with python3 -B -m grin.bench.hosted."""
import asyncio
import csv
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from time import monotonic_ns

from grin.hosted.transport import Codec
from grin.hosted.query import Catalogue, Client, Server
from grin.hosted.discovery import advertise, browse

BASE = Path(__file__).resolve().parents[1]
HOST = "127.0.0.1"
OUT = csv.writer(sys.stdout, lineterminator="\n")


async def measure(codec):
    data = json.loads((BASE / "examples/mixer.json").read_text())
    controls = Catalogue(data, origin=1, revision="per-target", framing="datagram")
    values = {n["path"]: n["default"] for n in data["parameters"]}
    path = data["parameters"][0]["path"]
    server = Server(
        codec,
        controls,
        lambda: values,
        lambda request: True,
        name="GRIN P8",
        osc_host=HOST,
        osc_port=9001,
    )
    _, port, *_ = await server.start(HOST)
    try:
        start = monotonic_ns()
        async with advertise("GRIN-P8-" + str(port), HOST, port) as local:
            found = await browse(HOST, duration=2.5)
            if not any(
                s.name == local.name
                and s.port == port
                and s.parsed_addresses() == [HOST]
                for s in found
            ):
                raise RuntimeError("Missing P8 provider")
            OUT.writerow(["advertise_and_browse", 0, monotonic_ns() - start])
            async with Client(codec, HOST, port) as peer:
                for i in range(101):
                    start = monotonic_ns()
                    item = await peer.get(path)
                    duration = monotonic_ns() - start
                    if (
                        item["VALUE"] != [values[path]]
                        or controls.compatibility(path, item) != "compatible"
                    ):
                        raise RuntimeError("Unexpected snapshot")
                    OUT.writerow(["http", i, duration])
    finally:
        await server.close()


if __name__ == "__main__":
    OUT.writerow(["operation", "request", "elapsed_ns"])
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
