<!-- Copyright 2026 Timothy Place -->

# The cost of one gain change

## What you would naturally write

A fader moves. Your controller sends `/gain` with the linear value 0.5.
The receiver needs 16 bytes. How much code should the sender carry?

Start with the same encoder you would use for an address read from a
configuration file. Here `gain_path` is a terminated byte array containing
`/gain`. Give the encoder five bytes of address. It supplies the terminator
and padding. The float argument holds the IEEE binary32 bits for 0.5.

<!-- source: tutorial/packet_cost.cpp#dynamic -->
```cpp
constexpr grin::word half = 0x3f000000U;
const grin::argument value{'f', half, {}};
grin::byte           first[gain::size]{};
grin::bytes          general{};
if (!grin::encode({first, sizeof first}, {gain_path, sizeof gain_path - 1}, &value, 1, general)) {
    return 1;
}
```

This general encoder can also send a string, a blob or a different list
of arguments. A small controller with one fixed message can make a
different choice.

## What it costs on the target

The [Cortex-M0 measurements](../../../embedded/results.csv) compare
three ways of writing the same packet with a changing payload. Each
probe takes an unaligned destination and checks its length.

| Writer | Linked code bytes | Stack bytes observed on success | Emulated instruction callbacks |
|---|---:|---:|---:|
| General encoder | 1,154 | 248 | 400 |
| Hand-written single message | 60 | 16 | 81 |
| Prepared message | 60 | 16 | 81 |

To reproduce these figures from `grin/`, use the
[pinned measurement tools](../../../embedded/README.md#reproduction)
and run the following commands in that Python environment.

```sh
python3 embedded/measure.py > /tmp/grin-packets.csv
grep '^cortex_m0,thumb-freestanding-eabi,0,' /tmp/grin-packets.csv
```

Read the `packet`, `direct` and `prepared` rows. Zig 0.13.0 compiled each
probe separately at `-Os` without LTO. The emulator counts executed
instructions and observes stack displacement on this input. Actual cycles
and worst-case stack require further evidence. An application that already
links the general encoder may save little by changing one call.

## How GRIN writes a fixed packet

Let the compiler prepare the address and type tag. The eight-byte padded
address and four-byte type string stay fixed. Only the final four bytes
change with the fader.

<!-- source: tutorial/packet_cost.cpp#fixed -->
```cpp
constexpr grin::byte gain_path[] = "/gain";
using gain                       = grin::prepared<gain_path, 'f'>;
static_assert(gain::size == 16);
```

<!-- source: tutorial/packet_cost.cpp#write -->
```cpp
grin::byte  second[gain::size]{};
grin::bytes packet{};
if (!gain::write({second, sizeof second}, half, packet)) {
    return 2;
}
```

`packet` borrows the array `second`. Keep the array alive and unchanged
until the transport releases it. Copying `packet` copies a pointer and a
length. Both copies still refer to the same bytes.

Now try to mute the channel with a buffer one byte short.

<!-- source: tutorial/packet_cost.cpp#fail -->
```cpp
const auto failed = gain::write({second, sizeof second - 1}, 0U, packet);
if (failed.code != grin::fault::no_space || failed.offset != sizeof second) {
    return 4;
}
```

On `no_space`, `offset` gives the required capacity. The previous packet
still contains 0.5. Sending it after a failed write would repeat the old
level. Check the result before handing anything to the transport.

Try passing `0.5F` in place of `half` to the prepared writer. The compiler
rejects it. The writer takes unsigned 32-bit words, and a numeric cast to
integer would lose the fraction. For a native float, use a typed method.
It preserves the binary32 representation.

<!-- source: tutorial/packet_cost.cpp#typed -->
```cpp
using level = grin::method<gain_path, float>;
grin::byte  third[level::size]{};
grin::bytes typed{};
if (!level::write({third, sizeof third}, typed, 0.5F) || !grin::equal(typed, packet)) {
    return 6;
}
```

Run the [example](../../../tutorial/packet_cost.cpp) with
`./build/tutorial/packet_cost`. It compares all three packets against
a known byte sequence and checks the failed write.

<!-- stdout: packet_cost -->
```text
Three encoders agree on 16 bytes. Short write needs 16. Previous packet intact.
```

[Contents](../SUMMARY.md)
