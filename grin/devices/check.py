# Copyright 2026 Timothy Place
"""Build the board host and Pi bridge. Use real Linux tty and TCP paths."""
import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import pty
import select
import socket
import struct
import subprocess
import tempfile

BASE = Path(__file__).resolve().parent
GAIN = "/channel/1/gain"
PAN = "/channel/1/pan"


def field(s):
    raw = s.encode("ascii") + b"\0"
    return raw + bytes(-len(raw) % 4)


def read(client, n):
    data = bytearray()
    while len(data) < n:
        chunk = client.recv(n - len(data))
        if not chunk:
            raise ConnectionError("unexpected close")
        data.extend(chunk)
    return bytes(data)


def rpc(client, serial, path, expected, revision, write=False):
    request = (
        field("/grin/set" if write else "/grin/get")
        + field(",isf" if write else ",is")
        + struct.pack(">i", serial)
        + field(path)
    )
    if write:
        request += struct.pack(">f", expected)
    raw = struct.pack(">I", len(request)) + request
    client.sendall(raw[:3])
    client.sendall(raw[3:])
    response = (
        field("/grin/accepted" if write else "/grin/value")
        + field(",isif")
        + struct.pack(">i", serial)
        + field(path)
        + struct.pack(">if", revision, expected)
    )
    if (
        read(client, 4) != struct.pack(">I", len(response))
        or read(client, len(response)) != response
    ):
        raise ValueError("unexpected session response")


def trace(port):
    def connect():
        return socket.create_connection(("127.0.0.1", port), timeout=5)

    with connect() as s:
        forged = field("/grin/connect") + field(",i") + struct.pack(">i", 50)
        s.sendall(struct.pack(">I", len(forged)) + forged)
        if s.recv(1):
            raise ValueError("forwarded a controller-issued handshake")
    with connect() as s:
        rpc(s, 1, GAIN, -6, 1, True)
        rpc(s, 1, GAIN, -6, 1, True)
        rpc(s, 2, GAIN, -6, 1)
    with connect() as s:
        rpc(s, 1, GAIN, -6, 1)
        rpc(s, 2, PAN, 0.25, 1, True)
        rpc(s, 3, PAN, 0.25, 1)


def stop(process):
    if process.poll() is None:
        process.terminate()
    process.wait(timeout=5)


def run(jvm):
    with tempfile.TemporaryDirectory() as temp, ExitStack() as managed:
        for name in ("pi", "pico"):
            subprocess.run(
                ["sh", BASE / name / "build.sh", Path(temp) / name], check=True
            )
        master, slave = pty.openpty()
        for fd in (master, slave):
            managed.callback(os.close, fd)
        bridge = subprocess.Popen(
            [Path(temp) / "pi", os.ttyname(slave), "0"], stderr=subprocess.PIPE
        )
        managed.callback(stop, bridge)
        if not select.select([bridge.stderr], [], [], 5)[0]:
            raise TimeoutError("bridge startup")
        status = bridge.stderr.readline().split()
        if len(status) != 2 or status[0] != b"listening":
            raise RuntimeError("tty startup failed")
        device = subprocess.Popen([Path(temp) / "pico"], stdin=master, stdout=master)
        managed.callback(stop, device)
        port = int(status[1])
        trace(port)
        if jvm:
            subprocess.run(
                ["sh", BASE / "controller/run.sh", str(port)], check=True, timeout=120
            )
        if bridge.poll() is not None or device.poll() is not None:
            raise RuntimeError("device or bridge stopped")
        print("Device trace passed over Linux TCP and pseudo-terminal")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--jvm", action="store_true")
    run(parser.parse_args().jvm)
