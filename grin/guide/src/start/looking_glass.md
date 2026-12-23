<!-- Copyright 2026 Timothy Place -->

# Through the looking-glass

A fader marked **gain** might use a linear factor or decibels. In one
case zero silences the instrument. In the other it leaves the level
unchanged. Can your controller tell which one it found?

Run [looking_glass.cpp](../../../tutorial/looking_glass.cpp) from the GRIN directory.

```sh
./build/tutorial/looking_glass
```

<!-- stdout: looking_glass -->
```text
/synth/gain matches linear, rejects dB
/grin/watch -> /grin/snapshot id=1 revision=0 value=1.00
/grin/set -> /grin/accepted id=2 revision=1 value=0.50
/grin/update id=1 revision=1 value=0.50
/grin/unwatch -> no reply, watch closed
```

## Find a control you can use

Here the controller already has a trusted connection. It searches the
synth's published catalogue in memory. Finding a device on a network
is a separate step. The optional [hosted adapters](../../../hosted/README.md)
show DNS-SD and OSCQuery.

Use [the panel's own declaration](conversation.md) as the test.
`can_bind(panel::gain)` looks for a writable linear parameter at
`/synth/gain` with a range of 0 to 1, a default of 1 and a policy that
rejects values outside the range. A watch also needs read and observe
access.

<!-- source: tutorial/looking_glass.cpp#discover -->
```cpp
const auto& method  = synth::published.nodes[i];
const auto& access  = synth::voice.entries[i];
const auto& offered = synth::controls[i];
if (method.role == grin::operation::parameter && grin::equal(method.path, wanted.path)
    && grin::equal(method.signature, {tag, 1}) && access.readable && access.observable && access.writable
    && offered.writable && grin::compare(wanted, offered) == grin::compatibility::compatible) {
    return true;
}
```

The three tables come from [the same voice](../../../tutorial/voice.h).
At each index we inspect the method, its access flags and its meaning.
The example changes the expected unit to decibels and tries again.
The path and float type still match, but the binding fails. A third
check with an unspecified unit also leaves the fader disconnected.
Copying the synth's declaration into the panel would hide both problems.

## Keep the fader current

A single read can get out of date before you start listening.
`grin::watch()` asks for the initial value and future changes in one
request. Like `grin::get()`, it carries only the ID and path on the wire.
The host registers the watch and captures the initial state in one
serialized operation. Save the ticket that comes with the snapshot.

<!-- source: tutorial/looking_glass.cpp#watch -->
```cpp
synth::cable      wire;
grin::observation first{}, accepted{}, change{};
if (!wire.exchange(grin::watch(), panel::gain, 1, first)
    || !wire.exchange(grin::set(0.5F), panel::gain, 2, accepted)) {
    return 2;
}
grin::bytes update{};
if (poll(wire, first.request, 3, update) != grin::outcome::ok || !update.size
    || !wire.collect(first.request, 3, update, change)) {
    return 3;
}
```

The change has two audiences. The writer receives `/grin/accepted`
on request 2. The watcher receives `/grin/update` on request 1.
Both see revision 1. Displaying the update sends nothing back to the
instrument.

The example calls `poll` after the edit with space ready for the reply.
A second poll finds the same revision and produces zero bytes. To finish,
the controller sends `/grin/unwatch` with the original ID. The host returns
no packet. The test checks that another poll reports an expired watch.

**Try it.** Give `collect` the writer's ticket by replacing its first
argument with `accepted.request`. The value and revision still agree.
The program fails the ticket check because this update belongs to the
watch. Restore `first.request` and rerun.

If a notification arrives before the snapshot or skips a revision,
treat the display as stale and request a fresh watch. Replace the session
on reconnect so late replies from the old connection cannot move the fader.

An ended watch holds a host record until its original deadline so the host
can recognize a repeated unwatch. If its last record expires at tick 100,
a replacement may still get `busy` at 99. Leave room for a replacement or
wait until 100. Next, [choose the exact sample for the change](schedule.md).
