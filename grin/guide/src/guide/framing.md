<!-- Copyright 2026 Timothy Place -->

# A packet across three writes

## What you would naturally write

A fader sends one OSC message at a time. A UDP receiver can read one
complete datagram and decode the packet. Move the same fader to a serial
cable and one read may contain half a message or the end of one followed
by the next. A pause in the stream tells you nothing about the boundary.

Our two endpoints agree to use SLIP. A byte `C0` marks an end. Inside
the packet, the sender writes `DB DC` for `C0` and `DB DD` for `DB`.
A pause between either pair tests whether the reader remembers the first
byte.

## What it costs on the target

Choose a binary32 payload whose bytes are `3F C0 DB 01`. Both special
bytes need escaping. GRIN adds an end marker at each side, so the
16-byte OSC packet occupies 20 bytes on the link. A safe allocation
for any packet of length N is 2N + 2 bytes. The receiver needs only
N bytes for a reconstructed packet.

On a Cortex-M0 model the [embedded receive probe](../../../embedded/probe.cpp)
took this same frame through GRIN's stream adapter. Its
[recorded row](../../../embedded/results.csv) shows 738 linked code
bytes, 216 bytes of observed stack and 616 emulated instruction callbacks
on success. That measurement includes the adapter and scratch storage.
It covers one complete frame in one call. USB service time and interrupt
costs are outside the measurement.

To reproduce the row, activate the
[pinned Python environment](../../../embedded/README.md#reproduction)
and run from `grin/`.

```sh
python3 embedded/measure.py > /tmp/grin-serial.csv
grep '^cortex_m0,thumb-freestanding-eabi,0,slip,' /tmp/grin-serial.csv
```

## How GRIN resumes a partial transfer

The [example](../../../tutorial/framing.cpp) gives the packet and the
encoded frame separate storage. The sender must retain `wire` unchanged
while any part of the frame is pending.

<!-- source: tutorial/framing.cpp#frame -->
```cpp
grin::byte  data[gain::size]{};
grin::byte  wire[2 * gain::size + 2]{};
grin::bytes packet{}, framed{};
if (!gain::write({data, sizeof data}, 0x3fc0db01U, packet)
    || !grin::frame(grin::framing::slip, packet, {wire, sizeof wire}, framed)) {
    return 1;
}
```

Set up one reader for this stream. Its state and scratch buffer survive
between calls.

<!-- source: tutorial/framing.cpp#reader -->
```cpp
grin::byte   scratch[gain::size]{};
grin::framer reader{};
reader.mode   = grin::framing::slip;
reader.buffer = {scratch, sizeof scratch};
```

The example connects the writer directly to the reader. Here, the count
the reader consumes is exactly the count the writer can release. On a
real link use the count the driver has finished copying. A driver that
still reads the buffer must first signal completion.

<!-- source: tutorial/framing.cpp#pump -->
```cpp
bool transfer(grin::transmission& writer, grin::framer& reader, std::size_t room, grin::bytes expected) {
    if (!room) {
        return writer.consume(0);
    }
    const auto n    = room < writer.pending.size ? room : writer.pending.size;
    const auto next = reader.advance({writer.pending.data, n});
    if (!next.consumed || !writer.consume(next.consumed)) {
        return false;
    }
    if (next.state == grin::progress::more) {
        return writer.pending.size != 0;
    }
    grin::message decoded{};
    return next.state == grin::progress::packet && !writer.pending.size && grin::decode(next.packet, decoded)
           && grin::equal(next.packet, expected);
}
```

`consume(0)` succeeds with data still pending. Return to the event loop
when the link stalls. Wait for a writable signal before trying again.
On receive, `advance` can stop at the first frame in a larger read.
Preserve any suffix after `consumed`. Decode or copy the returned packet
before another call can reuse the scratch storage.

The first transfer stops immediately after `DB`. The next accepts no
bytes. The last starts with `DC`, completing the escape. Restarting from
the beginning would send a second boundary inside the message.

<!-- source: tutorial/framing.cpp#split -->
```cpp
grin::transmission writer{};
if (!writer.start(framed) || !transfer(writer, reader, 15, packet)) {
    return 3;
}
const auto tail = writer.pending;
if (tail.size != 5 || !transfer(writer, reader, 0, packet) || writer.pending.data != tail.data
    || writer.pending.size != tail.size) {
    return 4;
}
if (!transfer(writer, reader, tail.size, packet) || writer.pending.size) {
    return 5;
}
```

This one-frame test treats a discard as failure. A continuous SLIP
receiver can resume after the discarded frame's end marker. To try the
split, run `./build/tutorial/framing`.

<!-- stdout: framing -->
```text
16 OSC bytes, 20 SLIP bytes. After a stall, 5 bytes remain. One packet decoded.
```

[Contents](../SUMMARY.md)
