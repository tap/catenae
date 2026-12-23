# Copyright 2026 Timothy Place
"""Independent OSC and SLIP bytes against the host version of the board."""
import struct
import subprocess
import sys


def text(value):
    raw = value.encode("ascii") + b"\0"
    return raw + bytes(-len(raw) % 4)


def slip(raw):
    return (
        b"\xc0"
        + raw.replace(b"\xdb", b"\xdb\xdd").replace(b"\xc0", b"\xdb\xdc")
        + b"\xc0"
    )


def connect(epoch):
    return slip(text("/grin/connect") + text(",i") + struct.pack(">i", epoch))


def request(index, name, value=None):
    write = value is not None
    raw = text("/grin/set" if write else "/grin/get") + text(",isf" if write else ",is")
    raw += struct.pack(">i", index) + text(name)
    if write:
        raw += struct.pack(">f", value)
    return slip(raw)


def reply(index, name, value, write=False):
    raw = text("/grin/accepted" if write else "/grin/value") + text(",isif")
    return slip(
        raw + struct.pack(">i", index) + text(name) + struct.pack(">if", 1, value)
    )


if __name__ == "__main__":
    gain, pan = "/channel/1/gain", "/channel/1/pan"
    first, second = connect(192), connect(219)
    sent = request(1, gain, -6)
    accepted = reply(1, gain, -6, True)
    abort = request(3, gain, 4)[:-1] + b"\xdb\x00\xc0"
    requests = [
        sent,
        connect(0),
        first,
        first,
        sent,
        sent,
        request(1, gain, -5),
        request(2, gain),
        abort,
        b"\xc0" + bytes(1028) + b"\xc0",
        second,
        request(1, gain),
        request(2, pan, 0.25),
        request(3, pan),
        request(4, pan, 2),
        request(4, pan),
    ]
    expected = [
        first,
        accepted,
        accepted,
        reply(2, gain, -6),
        second,
        reply(1, gain, -6),
        reply(2, pan, 0.25, True),
        reply(3, pan, 0.25),
        reply(4, pan, 0.25),
    ]
    result = subprocess.check_output(
        [sys.argv[1]], input=b"".join(requests), timeout=10
    )
    if result != b"".join(expected):
        raise ValueError("board output differs from expected SLIP transcript")
    print("board session and CDC framing checks passed")
