<!-- Copyright 2026 Timothy Place -->

# Everything in its own time

Play one second of A at 440 Hz. Halfway through the note, halve the
gain. Can you hear the change if the audio driver asks for 127 samples
at a time?

Run the program without an argument to check the samples in memory.
To listen, give it a fresh filename. The program replaces that file if
it already exists.

```sh
./build/tutorial/schedule build/gain.wav
```

<!-- stdout: schedule -->
```text
Gain changed at frame 24000. Blocks of 1, 64 and 127 gave identical samples.
```

Open `build/gain.wav` in an audio player. At 48 kHz the edit belongs
at frame 24,000. That is the first sample of a 64-frame block, but it
falls 124 samples into a 127-frame block.

## Date the packet

[schedule.cpp](../../../tutorial/schedule.cpp) uses an artificial clock
in one NTP era. The high 32 bits count seconds. Half a second is bit 31
of the fractional part. Our clock maps the origin to frame zero in
epoch 7.

<!-- source: tutorial/schedule.cpp#date -->
```cpp
constexpr grin::time_tag origin      = grin::time_tag{100} << 32U;
constexpr grin::time_tag half_second = grin::time_tag{1} << 31U;
constexpr grin::mapping  clock_map{origin, {0, 7}, synth::rate, synth::rate};
```

Reuse the local writer from lesson 2. Put its message into a dated OSC bundle. Inspect the whole bundle
before using the message. This exercise expects one direct child.

<!-- source: tutorial/schedule.cpp#bundle -->
```cpp
if (!fader::write({field, sizeof field}, packet, 0.5F)
    || !grin::bundle({wire, sizeof wire}, origin + half_second, &packet, 1, scratch, dated)) {
    return false;
}
grin::dated_message item{};
grin::traversal     list{&item, 1, 0};
if (!grin::inspect(dated, scratch, list) || list.used != 1 || item.depth != 1) {
    return false;
}
```

## Prepare once and render in pieces

After checking the value, the example copies the gain into a one-event
window. The date already names the desired instant. The 64-frame latency
in `at` applies only to immediate messages.

<!-- source: tutorial/schedule.cpp#window -->
```cpp
using timeline = grin::window<float, 1, 0>;
```

<!-- source: tutorial/schedule.cpp#commit -->
```cpp
const auto when = grin::at(item.date, clock_map, {0, 7}, 64);
timeline   owner{};
owner.pending.start  = {0, 7};
owner.pending.frames = synth::rate;
return when.code == grin::timing::ok && owner.commit(when.due, 0, host.target.value) == grin::timing::ok
       && owner.seal(plan) == grin::timing::ok;
```

The sealed plan owns a float. The wire buffers can go away. In each
block the visitor gives us an offset. Render up to that point, change
the gain, then finish the block.

<!-- source: tutorial/schedule.cpp#render -->
```cpp
unsigned   cursor = 0;
const auto fill   = [&](unsigned end) noexcept {
    for (; cursor < end; ++cursor) {
        audio[start + cursor] = synth::sample(start + cursor, synth::controls[1].initial, gain);
    }
};
const auto change = [&](unsigned offset, float level) noexcept {
    fill(offset);
    gain = level;
    ++edits;
};
if (timeline::visit(plan, {start, 7}, count, change) != grin::timing::ok) {
    return false;
}
fill(count);
```

**Try it.** Add `96U` to the list of block sizes. The sample check still
passes. Change the date to `origin + half_second + 1U`. One tick moves
the edit to frame 24,001 and the frame check fails. Frame 24,000 is a
zero crossing of the 440 Hz tone. Both gains give the same PCM value
there, so a sample comparison alone would miss this one-frame error.
The [scheduling chapter](../guide/time.md) explains the rounding.

This is an offline render. The [oscillator and WAV writer](../../../tutorial/tone.h)
belong to the example. To see two filter changes alongside MIDI and a
physical control, follow the [Catenae integration](../../../integration/README.md).
