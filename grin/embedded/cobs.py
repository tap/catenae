# Copyright 2026 Timothy Place
"""O70 capacity experiment. No firmware dependency or protocol negotiation."""
import struct


def frame(packet):
    data = bytearray([0])
    code = 0
    for value in packet:
        if value:
            data.append(value)
            if len(data) - code < 255:
                continue
        data[code] = len(data) - code
        code = len(data)
        data.append(0)
    data[code] = len(data) - code
    data.append(0)
    return bytes(data)


def decode(data):
    if not data.endswith(b"\0") or len(data) < 2 or 0 in data[:-1]:
        raise ValueError("missing or misplaced separator")
    payload = bytearray()
    start = 0
    while start < len(data) - 1:
        stop = start + data[start]
        if stop >= len(data):
            raise ValueError("truncated block")
        payload.extend(data[start + 1 : stop])
        if data[start] != 255 and stop < len(data) - 1:
            payload.append(0)
        start = stop
    return bytes(payload)


def slip_size(packet):
    return len(packet) + packet.count(192) + packet.count(219) + 2


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    assert frame(b"\x01\x02\0\x03") == b"\x03\x01\x02\x02\x03\0"
    for n in range(1025):
        for packet in (
            bytes(n),
            bytes([192]) * n,
            bytes([219]) * n,
            (bytes(range(256)) * 4)[:n],
        ):
            wire = frame(packet)
            assert decode(wire) == packet and len(wire) <= n + n // 254 + 2
            assert slip_size(packet) <= 2 * n + 2
    for fragment in (b"", b"\0", b"\x01", b"\x03\x01\0", b"\x01\0\0"):
        try:
            decode(fragment)
        except ValueError:
            pass
        else:
            raise AssertionError(fragment)
    values = [
        b"/gain\0\0\0,f\0\0" + struct.pack(">f", i / 16) for i in range(-512, 512)
    ]
    print("bytes over 1024 /gain messages")
    print("SLIP", sum(map(slip_size, values)))
    print("COBS", sum(len(frame(x)) for x in values))
