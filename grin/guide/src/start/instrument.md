<!-- Copyright 2026 Timothy Place -->

# Your first instrument

The first message said 0.5. The receiver must decide whether that means
half gain, half a decibel or something else. Give our synth two controls.
It starts at concert A with a linear gain of one.

```sh
./build/tutorial/instrument
```

<!-- stdout: instrument -->
```text
pitch 440 Hz, gain 0.50 (revision 1)
Rejected -6 as a linear gain. Revision unchanged.
```

## Declare the instrument

Open [voice.h](../../../tutorial/voice.h). A leaf names one method.
A group supplies a common path component. Combine capabilities with
`|`. A client can read either control, write it and observe changes.
A meter could advertise just `read | observe`. The owner still decides
which clients may use those capabilities. `declared` checks the whole
tree at compile time, including duplicate addresses.

<!-- source: tutorial/voice.h#catalogue -->
```cpp
inline constexpr auto editable = grin::access::read | grin::access::write | grin::access::observe;
inline constexpr auto voice    = grin::group("synth", grin::leaf("gain", "f", grin::operation::parameter, editable),
                                             grin::leaf("pitch", "f", grin::operation::parameter, editable));
inline constexpr grin::declared<voice> published{};
```

Both controls accept a float. The next table gives those floats meaning.
Each row names a path, unit, minimum, maximum, initial value, range
policy and permission to write. We take the path and writable flag
from the same leaf. The example checks both rows with `grin::valid`
before accepting an edit.

<!-- source: tutorial/voice.h#parameters -->
```cpp
inline constexpr std::array controls{grin::parameter{published.nodes[0].path, grin::unit::linear, 0.F, 1.F, 1.F,
                                                     grin::range_policy::reject, voice.entries[0].writable},
                                     grin::parameter{published.nodes[1].path, grin::unit::hertz, 20.F, 20000.F,
                                                     440.F, grin::range_policy::reject, voice.entries[1].writable}};
```

## Move one control

In [instrument.cpp](../../../tutorial/instrument.cpp), `writer_for` takes
the voice and the zero-based slot of its gain. Slot 0 supplies the path
`/synth/gain` and the tag `f`. The writer checks the argument type at
compile time. Giving it the native float `0.5F` produces the same 20 bytes
as lesson 1.

<!-- source: tutorial/instrument.cpp#apply -->
```cpp
using fader = grin::writer_for<synth::voice, 0>;

grin::control_result apply(float value, grin::parameter_state& state) {
    grin::byte    buffer[fader::size]{};
    grin::bytes   packet{};
    grin::message request{};
    if (!fader::write({buffer, sizeof buffer}, packet, value) || !grin::decode(packet, request)) {
        return grin::control_result::invalid;
    }
    const auto&   routes = synth::published.nodes;
    std::size_t   index{};
    grin::matches found{&index, 1, 0};
    if (grin::resolve(routes.data(), routes.size(), request, found) != grin::resolution::ok || found.used != 1
        || index != 0) {
        return grin::control_result::invalid;
    }
    constexpr bool allowed = true;
    return state.write(synth::controls[index], request, allowed);
}
```

`resolve` finds the address and checks the signature. This fader owns
only slot zero. The example trusts its own packet. A network receiver
must check permission for the peer and operation before calling
`write`.

<!-- source: tutorial/instrument.cpp#edit -->
```cpp
const auto&           gain = synth::controls[0];
grin::parameter_state state{{1, 0, gain.initial}};
if (apply(0.5F, state) != grin::control_result::ok || state.target.revision != 1
    || grin::differs(state.target.value, 0.5F)) {
    return 2;
}
if (apply(-6.F, state) != grin::control_result::invalid || state.target.revision != 1
    || grin::differs(state.target.value, 0.5F)) {
    return 3;
}
```

The state starts in session 1 at revision 0. A valid write moves the
target to revision 1. The next packet is perfectly good OSC. Its value
is outside the declared interval, so the instrument keeps the earlier
value and revision. A real knob marked −6 dB needs an explicit
[conversion](../guide/units.md).

**Try it.** Remove `grin::access::write` from `editable` and rebuild.
The writer reports `GRIN writer needs a writable leaf`. Restore it and
rename the pitch leaf to `gain`. This time the declaration itself fails
with `GRIN invalid space`. Restore `pitch` and rebuild.

Next, [ask the instrument where its fader is](conversation.md).
