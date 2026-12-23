# Copyright 2026 Timothy Place
"""Independent interop check with python-osc==1.9.3 on Linux."""
import ctypes as c
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from pythonosc.osc_message import OscMessage
from pythonosc.osc_message_builder import OscMessageBuilder


class Span(c.Structure):
    _fields_ = [("ptr", c.c_void_p), ("size", c.c_size_t)]

    def read(self):
        return c.string_at(self.ptr, self.size)


class Arg(c.Structure):
    _fields_ = [("bits", c.c_uint64), ("data", Span), ("tag", c.c_char)]


class Message(c.Structure):
    _fields_ = [("path", Span), ("tags", Span), ("payload", Span)]


def run(lib):
    lib.grin_encode_v1.argtypes = [
        Span,
        c.POINTER(Arg),
        c.c_size_t,
        c.c_void_p,
        c.c_size_t,
        c.POINTER(c.c_size_t),
    ]
    lib.grin_decode_v1.argtypes = [Span, c.POINTER(Message)]
    lib.grin_next_v1.argtypes = [c.POINTER(Message), c.POINTER(Arg)]
    for i in range(1024):
        sources = []

        def span(raw):
            block = c.create_string_buffer(raw)
            sources.append(block)
            return Span(c.addressof(block), len(raw))

        path = f"/channel/{i+1}/gain"
        values = [i - 512, (i - 512) / 16, "v" * (i % 13), bytes(range(1 + i % 17))]
        peer = OscMessageBuilder(address=path)
        for tag, value in zip("ifsb", values):
            peer.add_arg(value, tag)
        packet = peer.build().dgram
        msg = Message()
        assert not lib.grin_decode_v1(span(packet), c.byref(msg))
        assert msg.path.read() == path.encode() and msg.tags.read() == b"ifsb"
        args = (Arg * 4)(
            Arg(values[0] & 0xFFFFFFFF, Span(), b"i"),
            Arg(int.from_bytes(struct.pack(">f", values[1]), "big"), Span(), b"f"),
            Arg(0, span(values[2].encode()), b"s"),
            Arg(0, span(values[3]), b"b"),
        )
        for expected in args:
            got = Arg()
            assert not lib.grin_next_v1(c.byref(msg), c.byref(got))
            assert (got.tag, got.bits, got.data.read()) == (
                expected.tag,
                expected.bits,
                expected.data.read(),
            )
        n = c.c_size_t()
        result = c.create_string_buffer(128)
        assert not lib.grin_encode_v1(
            span(path.encode()), args, 4, result, 128, c.byref(n)
        )
        raw = result.raw[: n.value]
        assert raw == packet
        received = OscMessage(raw)
        assert received.address == path and received.params == values
    print("python-osc passed 1024 pairs")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    with tempfile.TemporaryDirectory() as d:
        so = Path(d) / "grin.so"
        subprocess.run(
            [
                os.getenv("CXX", "g++"),
                "-std=c++17",
                "-fPIC",
                "-shared",
                "-O2",
                "-fno-exceptions",
                "-fno-rtti",
                "-Iinclude",
                "src/osc.cpp",
                "capi/grin.cpp",
                "-o",
                so,
            ],
            cwd=Path(__file__).resolve().parents[1],
            check=True,
        )
        run(c.CDLL(str(so)))
