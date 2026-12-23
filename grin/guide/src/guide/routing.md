<!-- Copyright 2026 Timothy Place -->

# Which channels hear a message?

## What you would naturally write

A mixer has a gain for every channel. For `/channel/10/gain` it makes
sense to walk the channel list until you find channel 10. Now give the
controller a button that sends `/channel/*/gain`.

If you turn each matching knob as you walk, what happens when you reach a
third channel and have room for only two scheduled changes? Two channels
may already have moved. The controller asked for one operation.

Separate finding destinations from changing them. The first job gives
you a list of indices. The second decides whether the whole list can
run.

## What it costs on the target

For a single literal in a catalogue of 4,096 regular paths, these were
the [P7 results](../../../bench/profiles.csv) on Linux x86-64 with GCC
14.2.0, `-Os` and no LTO. Setup includes generating the paths.

| Strategy | Setup | Time per lookup | Additional static storage in the test |
|---|---:|---:|---:|
| Scan | 0.18 ms | 26.15 µs | 0 bytes |
| Sorted index | 1.08 ms | 0.219 µs | 8,224 bytes |

The index paid for its extra setup time after about 35 literal queries
on this run. A pattern still visits the catalogue. In a separate
[512-entry sweep](../../../bench/sweep.md), a pattern with one match
took 73.2 µs and one matching all 512 took 74.5 µs. A small result set
can still entail a full scan.

What if the sender needs only one channel? A [separate experiment](../../../audits/probes/writer_size.sh)
linked just the writer for channel 1. With 1, 16 and 128 declared gains,
both the explicit path and the derived writer used 1,191 bytes of code and
143 bytes of read-only data on this host. The receiver still needs its
catalogue for lookup. Run `sh audits/probes/writer_size.sh` from `grin/`.

Reproduce the lookup experiments from `grin/` with GCC, GNU binutils and
Python 3.11 or newer.

```sh
python3 -B bench/profiles.py > /tmp/grin-profiles.csv
sh bench/sweep.sh > /tmp/grin-sweep.csv
```

Compare `hybrid` and `sorted` for profile 7 with `lto=0`. Divide
`elapsed_ns` by `rounds` for each row. For `wildcard_hits` in the sweep,
take the median of five such values per match count. These host timings
vary with load. Measure the intended catalogue on the target.

## How GRIN keeps declaration order

Declare channels 9, 10 and 11 in that order. The type `declared` validates
the catalogue at compile time. The index borrows its descriptors. Both
objects live for the duration of the program.

<!-- source: tutorial/routing.cpp#catalogue -->
```cpp
constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
constexpr auto gain     = grin::leaf("gain", "f", grin::operation::parameter, editable);
constexpr auto channels = grin::indexed<3>("channel", 9, gain);

constexpr grin::declared<channels>  mixer{};
constexpr grin::lookup<mixer.count> index_by_path{mixer.nodes.data()};
```

The numbers 9, 10 and 11 label channels on the panel. The slots in
the table are 0, 1 and 2. A local writer for slot 1 therefore sends
`/channel/10/gain`. It checks the whole declaration and refuses a leaf
without write access. Try changing the argument to an integer. A tag of
`f` requires a `float`.

<!-- source: tutorial/routing.cpp#local -->
```cpp
using middle = grin::writer_for<channels, 1>;
grin::bytes packet{};
if (!middle::write({wire, sizeof wire}, packet, 0.5F) || !grin::decode(packet, message)) {
    return 1;
}
```

Alphabetically, 10 precedes 9. The index sorts references and preserves
the original array. Both lookups below return slot 1 for channel 10.
The [program](../../../tutorial/routing.cpp) decodes the packet before
either lookup.

<!-- source: tutorial/routing.cpp#literal -->
```cpp
std::size_t   slot{};
grin::matches hit{&slot, 1, 0};
if (grin::resolve(mixer.nodes.data(), mixer.count, message, hit) != grin::resolution::ok || hit.used != 1
    || slot != 1) {
    return 2;
}
slot = mixer.count;
if (index_by_path.find(message, hit) != grin::resolution::ok || hit.used != 1 || slot != 1) {
    return 3;
}
```

A wildcard describes a set of destinations at runtime. Use `encode` to
send the pattern, then decode it into `message`. Reserve just two result
slots and check that both sentinel values survive rejection. Then offer
all three slots.

<!-- source: tutorial/routing.cpp#wildcard -->
```cpp
std::size_t   slots[] = {99, 99, 99};
grin::matches group{slots, 2, 0};
if (index_by_path.find(message, group) != grin::resolution::full) {
    return 5;
}
if (group.used || slots[0] != 99 || slots[1] != 99) {
    return 6;
}
group.capacity = mixer.count;
if (index_by_path.find(message, group) != grin::resolution::ok || group.used != 3) {
    return 7;
}
```

On success, only the first `group.used` indices are meaningful. On failure,
ignore the whole result, including any count left over from a previous
call. Before applying the changes, check permissions, units, value ranges
and scheduling capacity for every destination. The
[transaction test](../../../tests/transaction.cpp) shows this extra step
for a shared authority.

Run `./build/tutorial/routing`.

<!-- stdout: routing -->
```text
Channel 10 occupies slot 1.
Two slots leave the result untouched. Three give 0 1 2.
```

[Contents](../SUMMARY.md)
