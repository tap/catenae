<!-- Copyright 2026 Timothy Place -->

# GRIN Reflects Interfaces Natively

Put a fader on a screen and a knob on a synthesizer. Turn the knob.
What makes the fader move? Now drag the fader while a note is playing.
Which sample hears the change?

[Getting Started](start/message.md) follows the gain control from its first
20 bytes to a sound you can hear. Five small C++17 programs build on a
single machine. A controller and a synth exchange real Open Sound Control
(OSC) packets in memory. Bring a compiler and CMake. You can leave the
network, audio drivers and Catenae out of the build.

The [Guide](guide/packet_cost.md) starts each chapter with a plausible
implementation, measures what it costs, and shows a working alternative.
Every chapter points to a complete program and the commands to run it.
Come back to the chapters in any order.

| Question | Start here |
|---|---|
| Can I write a preset without repeating each address? | [A local writer](start/instrument.md) |
| How do I read a control before I move it? | [Ask, set and ask again](start/conversation.md) |
| How does the panel follow the knob? | [Check the binding and watch](start/looking_glass.md) |
| What fits on a small controller? | [A prepared message](guide/packet_cost.md) |
| Can two faders safely share an address? | [Units and binding](guide/units.md) |
| How much work can one wildcard request? | [Routing](guide/routing.md) |
| Can I stop in the middle of an escape sequence? | [Stream framing](guide/framing.md) |
| Is a retry a second edit? | [Requests and revisions](guide/replay.md) |
| Can the pitch change if the gain fails? | [Admission](guide/transaction.md) |
| What does an immediate date mean? | [Scheduling](guide/time.md) |

## Choose the part you need

**The packet** is standard tagged OSC. Use the [codec](../../include/grin/osc.h)
directly when an existing peer already defines the addresses and their meaning.
The caller owns all the memory. A decoded path or string points into the packet.

**The interface** gives an address a role, type and access rules. A parameter
also has a unit, limits, a default and a policy for out-of-range values.
The controller can compare these with its own expectations before it writes.

**The conversation** is optional. An endpoint can own some controls and watch
others. A host answers for the controls it owns. A remote keeps track of its
questions. Both roles can share a process or a device. The examples use the
`/grin/` convention by agreement between the two ends. Ordinary OSC peers
need their own agreed conventions.

**The application** decides whom to trust, where to send bytes, how to
synchronize clocks and when to publish changes. The [hosted
adapters](../../hosted/README.md) cover network discovery and OSCQuery.
The [embedded links](../../embedded/README.md) cover serial and device I/O.
The [Catenae example](../../integration/README.md) adds a real processing
chain. See the [public API audit](../../audits/public-api.md) before building
a bridge or shipping a controller.
