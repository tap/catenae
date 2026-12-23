<!-- Copyright 2026 Timothy Place -->

# Two ends of a conversation

When you open a controller, where should its gain fader start? Ask the synth.
Then move the fader to half gain and read it back.

Run [conversation.cpp](../../../tutorial/conversation.cpp) from the GRIN directory.

```sh
./build/tutorial/conversation
```

<!-- stdout: conversation -->
```text
/grin/get -> /grin/value id=1 revision=0 value=1.00
/grin/set -> /grin/accepted id=2 revision=1 value=0.50
/grin/get -> /grin/value id=3 revision=1 value=0.50
```

Each request gets a new ID. The revision only advances when the synth
accepts the edit. The last two replies agree on revision 1. This tells
you which target the host accepted. When you hear it depends on the audio
schedule.

## Follow the first question

GRIN defines an optional convention for asking questions with ordinary
OSC messages. Here are the first two packets, with their type tags.

| Direction | OSC address | Tags | Arguments |
|---|---|---|---|
| Controller to synth | `/grin/get` | `,is` | `1 "/synth/gain"` |
| Synth to controller | `/grin/value` | `,isif` | `1 "/synth/gain" 0 1.0` |

The ID and target path come back together. The host adds a revision and
a float. Peer identity and session generation come from the transport.
Our [cable](../../../tutorial/link.h) connects two trusted participants
in memory on one thread.

<!-- source: tutorial/link.h#owners -->
```cpp
static constexpr grin::binding     link{7, 2};
static constexpr grin::time_tag    expiry = 100;
grin::endpoint<controls.size(), 0> instrument{};
grin::session<3, controls.size()>  host{link.peer, link.session};
grin::remote<2>                    controller{link};
```

The endpoint holds the synth's current targets. We initialize them from
the defaults in the catalogue checked in lesson 2. The session has room
for three request records, including completed requests kept for retries.
The controller has two slots for outstanding operations. Ticks in this
example start at 1. Records expire at tick 100.

<!-- source: tutorial/link.h#exchange -->
```cpp
bool exchange(grin::intent kind, const grin::parameter& control, float value, grin::time_tag now,
              grin::observation& result) {
    grin::ticket sent{};
    grin::bytes  packet{}, reply{};
    if (controller.submit(kind, control, value, now, expiry, {outgoing, sizeof outgoing}, packet, sent)
        != grin::outcome::ok) {
        return false;
    }
    return serve(packet, now, reply) && collect(sent, now, reply, result);
}
```

`submit` writes the request and hands us a ticket. `serve` decodes those
bytes and calls the host. A network application must authenticate the
peer and authorize each operation before accepting it.

<!-- source: tutorial/link.h#serve -->
```cpp
grin::message request{};
if (!grin::decode(packet, request)) {
    return false;
}
constexpr bool allowed = true;
const auto status = host.request(link.peer, link.session, allowed, now, expiry, controls, instrument.hosts,
                                 request, {incoming, sizeof incoming}, reply);
```

`collect` decodes the reply from a second buffer. The controller checks
the answer against its pending operations. The cable also checks that this
reply belongs to the particular exchange we just made.

<!-- source: tutorial/link.h#receive -->
```cpp
grin::message response{};
if (!grin::decode(reply, response)
    || controller.receive(link, now, response, result) != grin::control_result::ok
    || !sent.accepts(result.request)) {
    return false;
}
```

The question, edit and confirmation use the same path. A get ignores
the float argument and sends only the ID and path.

<!-- source: tutorial/conversation.cpp#exchange_gain -->
```cpp
synth::cable      wire;
const auto&       gain = synth::controls[0];
grin::observation before{}, accepted{}, after{};
if (!wire.exchange(grin::intent::get, gain, 0.F, 1, before)
    || !wire.exchange(grin::intent::set, gain, 0.5F, 2, accepted)
    || !wire.exchange(grin::intent::get, gain, 0.F, 3, after)) {
    return 1;
}
```

**Try it.** Change the last tick from 3 to 100 and rebuild. The program
stops after the second line. A request whose deadline has arrived cannot
start. Restore 3 before moving on to [watching a control](looking_glass.md).
