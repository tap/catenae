<!-- Copyright 2026 Timothy Place -->

# What if the reply gets lost?

## What you would naturally write

You move the gain fader to 0.5. The controller sends a write and hears
nothing. If the request was lost, you want to try again. If the receipt
was lost, the instrument already moved the fader. From the controller
both cases look the same.

It is tempting to call the [conversation](../start/conversation.md)
example's `exchange` again. Each call submits a fresh request. Imagine
that a performer has since turned the physical knob up to 0.8. A new
write would undo that edit.

A **request ID** identifies one question or edit within a session. A
**revision** identifies a version of a particular control's target.
Retry the old request while the instrument can still answer it. Ask
separately for the current value if that is what the display needs.

## What it costs on the target

The [example](../../../tutorial/replay.cpp) gives the controller one
pending slot and the host one record. Run it from `grin/` after configuring
the tutorial build.

```sh
cmake --build build
./build/tutorial/replay
```

<!-- stdout: replay -->
```text
set 40 bytes, accepted 48 bytes, identical replay, revision 1
client busy at 2, host busy at 4, old ID expired at 5
get 32 bytes, value 44 bytes, ID 2 reads 0.50
```

The write uses 12 bytes for `/grin/set`, eight for the type string,
four for the request ID, 12 for `/synth/gain` and four for the float.
The example checks these packet lengths before printing. One exchange
costs 88 OSC bytes. Losing the receipt and repeating both packets
doubles that to 176 bytes sent, before transport framing.

A read takes 32 bytes. The `,is` type string fits in four bytes and
the request carries only the ID and path. That saves four bytes of
type string and four bytes of payload compared with the write.

The slots have different lifetimes. We count both ends in the same test
ticks so you can see where they overlap.

| Tick | Controller | Host |
|---|---|---|
| 1 | Saves write 1 until tick 10 or a reply | Accepts it and retains the result until tick 5. The reply is lost. |
| 2 | Cannot submit a read while the write is pending | Receives nothing |
| 3 | Resends the saved bytes and receives the receipt | Repeats the answer for write 1 |
| 4 | Submits read 2 | Still holds record 1 and reports busy locally |
| 5 | The test injects a late copy of write 1 | Rejects the old ID even though the record has expired |
| 6 | Resends read 2 | Answers with revision 1 |

Budget host records for **all** requests in the retention window.
That includes completed reads and writes. Ending a watch also leaves
its host record occupied until the original deadline, so a repeated
unwatch can be recognized. A busy result is local to the caller of the
API. The example has no automatic busy message on the wire.

## How GRIN recognizes a retry

Submit the edit once. `grin::set(0.5F)` describes the edit and
[`panel::gain`](../start/conversation.md) supplies the controller's
contract. The ticket identifies the request. The view `write` borrows
the packet in `saved`. Keep those bytes unchanged until you have finished
retrying and every transport loan has ended.

<!-- source: tutorial/replay.cpp#send -->
```cpp
instrument      synth_host;
grin::remote<1> client{synth_link};
grin::byte      saved[40]{};
grin::bytes     write{};
grin::ticket    edit{};
if (client.submit(grin::set(0.5F), panel::gain, 1, 10, {saved, sizeof saved}, write, edit) != grin::outcome::ok) {
    return 1;
}
```

At the host, `deliver` decodes each packet. The session owns one record
for this peer and generation. The permission argument is true only
because the example uses a trusted in-process link. A real application
must authorize each request, including retries.

<!-- source: tutorial/replay.cpp#deliver -->
```cpp
grin::outcome deliver(grin::bytes packet, grin::time_tag now, grin::time_tag until, grin::storage dest,
                      grin::bytes& reply) {
    grin::message request{};
    if (!grin::decode(packet, request)) {
        return grin::outcome::malformed;
    }
    return host.request(synth_link.peer, synth_link.session, true, now, until, synth::controls, state.hosts,
                        request, dest, reply);
}
```

The harness withholds the first receipt from the controller and keeps
it for comparison. At tick 2 the pending edit occupies the controller's
only slot. The read fails locally and consumes no ID.

<!-- source: tutorial/replay.cpp#ask -->
```cpp
grin::byte   buffer[32]{};
grin::bytes  read{};
grin::ticket query{};
const auto   ask = [&](grin::time_tag now) {
    return client.submit(grin::get(), panel::gain, now, 10, {buffer, sizeof buffer}, read, query);
};
if (ask(2) != grin::outcome::busy) {
    return 3;
}
```

At tick 3, deliver exactly the same write packet again.
`confirm` decodes the new answer, passes it to `client.receive` and checks
the ticket, revision and value. A change to the request's value under
the same live ID would yield `conflict`.

<!-- source: tutorial/replay.cpp#retry -->
```cpp
if (synth_host.deliver(write, 3, 9, inbox, replay) != grin::outcome::ok || !grin::equal(lost, replay)
    || !confirm(client, 3, replay, edit) || target.revision != 1) {
    return 4;
}
```

The second delivery proposes a deadline of 9. The original record still
expires at 5. Once the controller has the receipt its slot is free, so
`ask` can encode a read. The host needs another tick to free its own slot.

<!-- source: tutorial/replay.cpp#expire -->
```cpp
grin::bytes reply{};
if (ask(4) != grin::outcome::ok || synth_host.deliver(read, 4, 9, inbox, reply) != grin::outcome::busy) {
    return 5;
}
if (synth_host.deliver(write, 5, 9, inbox, reply) != grin::outcome::expired) {
    return 6;
}
if (synth_host.deliver(read, 6, 9, inbox, reply) != grin::outcome::ok || !confirm(client, 6, reply, query)) {
    return 7;
}
```

Choose a retry window that fits inside the host's retention period,
allowing for transit time. After an uncertain timeout, read back the
target before deciding whether to issue a new edit. A receipt describes
the accepted target. Audio execution needs its own evidence.

On reconnect, establish a fresh authenticated binding and session
generation, discard old tickets and take a fresh snapshot. The host's
in-memory history cannot establish what survived a restart. The OSC
packets here carry no session generation. A connectionless transport
needs its own way to authenticate and bind each datagram to the right
session before using this convention.

[Contents](../SUMMARY.md)
