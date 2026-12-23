<!-- Copyright 2026 Timothy Place -->

# When two controls must move together

## What you would naturally write

A preset moves the synth up an octave and halves its gain. You could
send one message per control and apply each on arrival. Now imagine a
typo in the second message. The synth rejects a pitch of 10 Hz. What
level is the old note playing at?

The [voice](../../../tutorial/voice.h) starts at gain 1 and 440 Hz.
It accepts pitches from 20 to 20,000 Hz. The preset should leave those
initial values alone if either change fails. Send both messages in one
OSC bundle and give the receiver responsibility for that rule.

## What it costs on the target

The [example](../../../tutorial/transaction.cpp) measures the encoded
length and tests the receiver with two different change budgets.
From `grin/` run the compiled program.

```sh
./build/tutorial/transaction
```

<!-- stdout: transaction -->
```text
10 Hz rejected. Both targets unchanged.
68 bytes, 2 messages. One change slot is too few.
Gain 0.5, pitch 880 Hz. Both targets at revision 1.
```

| Field | Bytes |
|---|---:|
| Bundle marker and time tag | 16 |
| Two element lengths | 8 |
| `/synth/gain`, padded address, tags and float | 20 |
| `/synth/pitch`, padded address, tags and float | 24 |
| Total | 68 |

The extra letter in `pitch` pushes its terminated address across a
four-byte boundary. Grouping adds 24 wire bytes to the two messages.
Those sizes hold across targets. The receiver also needs one traversal
level, two message views and storage for the proposed targets. Their
native sizes depend on the compiler and architecture.

The budget counts changes. A single wildcard message can consume several
slots, as the [routing example](routing.md) illustrates.

## How GRIN prepares the pair

This preset belongs to the instrument. Both writers use the local
declaration, so a path change in the voice reaches the preset too.
Slot numbers follow declaration order. Swapping two float leaves can
change the destination without changing the type. Keep the aliases
beside the declaration or test the paths when reordering the voice.

<!-- source: tutorial/transaction.cpp#writers -->
```cpp
using gain  = grin::writer_for<synth::voice, 0>;
using pitch = grin::writer_for<synth::voice, 1>;
```

The bundle copies both messages into the caller's buffer with one time
tag. The sender's temporary arrays can go out of scope once the function
returns.

<!-- source: tutorial/transaction.cpp#bundle -->
```cpp
bool send(float hz, grin::storage wire, grin::bytes& packet) {
    grin::byte  a[gain::size]{}, b[pitch::size]{};
    grin::bytes pair[2]{};
    grin::level stack[1]{};
    return gain::write({a, sizeof a}, pair[0], 0.5F) && pitch::write({b, sizeof b}, pair[1], hz)
           && grin::bundle(wire, grin::immediate, pair, 2, {stack, 1}, packet);
}
```

First try the bad preset. Ten hertz is a perfectly valid OSC float.
Inspection succeeds. The resulting views borrow `wire`, which must stay
intact through preparation.

<!-- source: tutorial/transaction.cpp#inspect -->
```cpp
grin::byte          wire[68]{};
grin::bytes         packet{};
grin::level         stack[1]{};
grin::dated_message items[2]{};
grin::traversal     parsed{items, 2, 0};
if (!send(10.F, {wire, sizeof wire}, packet) || !grin::inspect(packet, {stack, 1}, parsed) || parsed.used != 2) {
    return 1;
}
```

The owner holds the current targets in `live`. For this trusted example
it authorizes both writes under the same execution authority, numbered
7. GRIN prepares a private copy and checks each change against the
control's policy. The bad pitch leaves the owner's values and revisions
untouched. The empty output proposal stays empty.

<!-- source: tutorial/transaction.cpp#prepare -->
```cpp
const std::array                      grants{grin::permission{7, true}, grin::permission{7, true}};
grin::transaction<synth::voice.count> owner{};
grin::proposal<synth::voice.count>    next{};
const auto                            prepare = [&](std::size_t budget) {
    return owner.prepare(parsed, synth::controls, grants, live, budget, next);
};
if (prepare(2) != grin::admission::invalid || !unchanged(live) || next.changes) {
    return 2;
}
```

Correct the pitch and inspect the replacement packet. Even with two
valid values, a budget of one must fail.

<!-- source: tutorial/transaction.cpp#capacity -->
```cpp
if (!send(880.F, {wire, sizeof wire}, packet) || !grin::inspect(packet, {stack, 1}, parsed)) {
    return 3;
}
if (prepare(1) != grin::admission::capacity || !unchanged(live) || next.changes) {
    return 4;
}
```

Give the owner room for two changes. A successful proposal contains
the new targets and the group's date. The last line makes the pair
visible to later calls on this one owner.

<!-- source: tutorial/transaction.cpp#publish -->
```cpp
if (prepare(2) != grin::admission::ok || next.changes != 2 || !unchanged(live)) {
    return 6;
}
if (next.authority != 7 || next.date != grin::immediate) {
    return 7;
}
live = next.targets;
```

The assignment is safe here because one thread owns the state. For a
separate audio thread, reserve queue space and hand off a whole group
through a synchronized queue. An accepted target and an audible change
are different events. The audio thread applies the pair at the agreed
frame and reports when it took effect. An immediate time tag requests
the earliest permitted application under the receiver's timing policy.

[Contents](../SUMMARY.md)
