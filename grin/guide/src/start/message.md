<!-- Copyright 2026 Timothy Place -->

# Your first message

Halve the synth’s linear gain. What actually travels down the wire?

This lesson builds a 20-byte OSC message for a synthesizer and reads it
back from memory. The sender and receiver share no C++ object describing
the instrument. They agree on an address and the meaning of a float.

## Build and run

Start in the directory containing GRIN's own `CMakeLists.txt`. In the
Catenae checkout on the `OSC` branch, run `cd grin` once. Stay here for
the rest of the book. Use CMake 3.25 or newer and a C++17 compiler.

```sh
cmake -S . -B build -DGRIN_BUILD_TUTORIAL=ON -DGRIN_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
./build/tutorial/message
```

With Visual Studio's multi-configuration generator, run
`build\tutorial\Release\message.exe` instead. Use that directory for
the other programs too.

<!-- stdout: message -->
```text
/synth/gain ,f 0x3f000000 (20 bytes)
```

The address takes 11 characters and a terminating zero. The type string
`,f` says one floating-point argument. Its terminator and padding bring
it to four bytes. The last four bytes hold the binary32 representation of
0.5, most significant byte first.

| Byte offset | Hexadecimal bytes | Meaning |
|---|---|---|
| 0 | `2f 73 79 6e 74 68 2f 67 61 69 6e 00` | /synth/gain |
| 12 | `2c 66 00 00` | Type string |
| 16 | `3f 00 00 00` | Half gain |

## Write only what you mean to send

Open [message.cpp](../../../tutorial/message.cpp). It uses the packet
codec alone. Supply the path length without the terminator. The encoder
adds the wire terminator, the comma and the padding.

<!-- source: tutorial/message.cpp#encode -->
```cpp
constexpr grin::byte address[] = "/synth/gain";
const grin::bytes    path{address, sizeof address - 1};
const grin::argument half{'f', 0x3f000000U, {}};
grin::byte           buffer[32]{};
grin::bytes          packet{};
if (!grin::encode({buffer, sizeof buffer}, path, &half, 1, packet)) {
    return 1;
}
```

The caller supplies 32 bytes. Only the first `packet.size` bytes belong
to this message. Always test the result before using that view.

## Read it back

<!-- source: tutorial/message.cpp#decode -->
```cpp
grin::message received{};
if (!grin::decode(packet, received)) {
    return 3;
}
grin::arguments fields{received};
grin::argument  first{};
if (received.tags.size != 1 || !fields.next(first) || first.tag != 'f') {
    return 4;
}
```

The decoder checks the packet. The application checks that it received
the type and address it expects. Keep the buffer alive and unchanged
while using the decoded views. The example compares every wire byte with
an independent fixture before checking the decoded value.

**Try it.** Shorten `buffer` to 19 bytes and rebuild. The program exits
with status 1 before printing any message. With 20 bytes it succeeds.
Restore 32, then [give the instrument two controls](instrument.md).
