<!-- Copyright 2026 Timothy Place -->

# A line of your own

[A line the caller owns](slapback.md) gave the library's delay its *line*: frames kept in
storage the caller supplies, a *backing*. The type that views them, `catenae::line<S, Ch>`,
is public, so a stage of your own can keep one. This chapter writes such a stage, a
freeze. It passes its input through until a host freezes it, then plays the newest
frames its line holds round as a loop, at any speed either way, read by Hermite's cubic.

The rest is as [Writing a stage](writing_a_stage.md) left it. This chapter covers what a
line adds, and two things it leaves to its author: holding every time to the line, and
the copy a kernel reads through.

## What you would naturally write

```cpp
float read(double behind) const {                         // frames behind the newest
    const double p = std::clamp(behind, 0.0, double(m_ring.size() - 1));
    const auto   i = (m_write + m_ring.size() - std::size_t(p)) % m_ring.size();
    return m_ring[i];                                     // and its neighbours, weighted
}
std::vector<float> m_ring;
std::size_t        m_write{};
```

A ring in a vector, an index taken modulo its size, and a clamp inside the read so that
no caller can reach past the ring.

## What it costs on the target

- **A vector is a heap.** catenae has none. The line's length is a number of the design,
  so its storage is a backing, as the slapback's was.
- **A clamp in the read is paid by every read.** The design's audit measured one in the
  line's own read on the host: 2 instructions a read, +3.8 % on `delay_line` at rest,
  past the ratchet's gate of 3 %, and +12.7 % on eight truncated reads of one line
  (`docs/design/taps.md`, section 3.4; its programs were not kept). And a clamp of the
  time alone does not make a read safe: the frame the time is counted from, the channel
  and a line never bound remain.
- **A ring read through the state is loaded again and again**, as a section below
  shows.

So the library's line checks nothing at the boundary level, and its read has no clamp.
The stage holds its times, once, where they enter.

## What catenae does instead

### The design and the stage

```cpp
{{#include ../../examples/freeze.h:design}}
```

A host freezes, and turns the speed, by a new design set between calls.

```cpp
{{#include ../../examples/freeze.h:stage}}
```

Two members are new. `backing_value` says the stage takes a backing and of what. The
state holds a `line<float, Ch>`: a pointer to the backing, the frames it holds and the
frame written next, 12 bytes where a pointer is 32 bits and 16 where it is 64. All zeros,
it views nothing, which is a state not yet reset. The latency is not exact: frozen, the
output is the loop.

### The backing and the reset

```cpp
{{#include ../../examples/freeze.h:backing}}
```

`backing_size()` is the values one state needs, from the design alone:
`line_frames_for<read>(longest)` is the frames a line holds so that a read may stand
`longest` frames behind its newest frame. A stage with a backing writes
`reset(state&, span<backing_value>)` and no other reset: it binds the line, which
empties it. The notebook makes a freeze for a longest loop of
8 frames, and it asks for 12 values: the loop's 8, the frame past its far end, and the 3
more that Hermite's read takes, 2 frames older than its time and 1 newer.

### The work

```cpp
{{#include ../../examples/freeze.h:run}}
```

Not frozen, `push` writes each frame over the oldest and the frame leaves as it came.
After a ramp of 20 frames through that line of 12, the caller's own array reads
13 to 20 and then 9 to 12: the newest twelve in a circle.

Frozen, nothing is written. A read's time is counted back from a frame the stage names,
here `before(write)`, the newest frame held. `delay_weights` makes the read, whole
frames, a fraction and Hermite's four weights, and `ln.read` sums it for a channel. The
point starts at Hermite's least, 1 frame behind the newest, and falls by `speed` each
frame, since forward in time is fewer frames behind. With a loop of 4 frames the
notebook reads 19, then 16, 17, 18 and round again; at a speed of -1, 19, 18, 17, 16.
At a whole time Hermite's cubic is the frame itself.

### The hold

```cpp
{{#include ../../examples/freeze.h:hold}}
```

This is the part the line leaves to you. A read is of frames the line holds only when
its time lies between two ends, and the line gives both: `line_least_frames<Read>(h)`
and `line_most_frames<Read>(length, h)`, where h is how far the frame the read counts
from stands after the newest frame. Here h is 0. Past the most, a read takes frames
from across the write point, or indexes outside the backing.

A stage holds a time where the time enters. In the library's stages that is a design's
time, at the reset and where a new design is taken up; a control's, each frame; a moving
point's, each frame. The freeze has two:

- **The loop's length** enters from the design, once a call. `held_loop` holds it to
  what the line's own `length` allows, not to the design's `longest_frames`. A design
  may be set since the reset with a longer one, and the line is as long as it was bound.
- **The read point** moves every frame, so it is held every frame. `held` is written so
  that a NaN, which fails every comparison, falls to the least. The whole frames are
  held again as integers, since a large `float` may round above the line.

The notebook drives both. A loop of a million frames at a speed of 3.75,
on the line of 12, plays values from 11.2500 to 19.0000, all inside what went in. A speed that is not a number reads 19, the frame before the newest, every frame.

At the audit level each of the line's members checks what it indexes
(`check::index_out_of_range`). Two misuses no check sees,
since they are inside the memory: a read across the write point of a line not written in
step, and a read of the whole line counted from the frame just pushed. The promise is
yours, as with any index of your own. It is an assumption of use, AOU-024 in
`docs/assumptions.md`.

### The kernel's copy

`run` begins with `line_type ln = st.line`, reads and pushes through `ln`, and stores
`write` back. The card allows it: a kernel may read through a local copy of the line.

The reason is aliasing. Where a store may alias the state, a loop that reads through it
loads the line's pointer and length again for every read. A local copy can stay in
registers.

What the copy buys is the compiler's to say. The design measured it on a multitap's
kernel in `float`, eight Hermite reads of one line at rest, in instructions a frame and,
on Hexagon, packets (`docs/sketches/taps/README.md`, "The kernel's copy"):

| The kernel reads the line through | m4-softfp | m4f | m33 | m55 | hexagon |
|---|--:|--:|--:|--:|--:|
| one copy | 2769.8 | 239.4 | 239.4 | 247.3 | 111.0 |
| a copy of that copy, made for each chunk | 2752.9 | 207.1 | 207.2 | 215.2 | 111.2 |

Read through the state itself the M4F counted 239.4 too: in `float` one copy gained
nothing there, and a second did, with the same bits. Hexagon's clang counted the two
forms within 3.5 % of each other. Yet when `delay_line` read through its state, that compiler loaded the
line's length again after every frame's stores, and the ratchet's
`delay_line_truncated_f32` rose 5.79 % (Bench run 50464406597). `delay_line` at rest now
reads through a copy, and no bit moved.

This is a code generator's effect, not the line's design, and the card promises nothing
of it. A copy is allowed, and whether it pays is found by counting your kernel on your
target. The freeze has no row in the ratchet, so this page gives no count for it.

### In a chain

```cpp
{{#include ../../examples/freeze.h:chain}}
```

```cpp
{{#include ../../examples/freeze.cpp:memory}}
```

```cpp
{{#include ../../examples/freeze.cpp:callback}}
```

The line is the caller's: a second of stereo and the read's frames, 2 × 48,004 values,
96,008, which is what the chain's `backing_sizes()` asks for. It is bound at the reset
by `catenae::backing<example::freeze_t>(s_line)`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target catenae_example_freeze
build/examples/catenae_example_freeze
```

```text
not frozen, the output is the input, bit for bit
frozen: 0.5000 at 480 Hz, 0.5000 at 720 Hz; the largest step on the left 0.0314, the tone's own 0.0314
at half speed: 0.5000 at 240 Hz, 0.5000 at 360 Hz
backward: 0.5000 at 480 Hz
not frozen again, the output is the input
CATENAE_EXAMPLE_DONE ok=1
```

The loop, a quarter second, holds 120 periods of the left's 480 Hz and 180 of the
right's 720 Hz, so its ends meet.

![Three spectra of the left channel, a 480 Hz tone at half of full scale frozen and played round: at a speed of 0.5 a single line at 240 Hz, at 1 at 480 Hz and at 2 at 960 Hz, each about 6 dB below full scale, with the floor more than 100 dB below it.](figures/freeze/speeds.svg)

## The card

```cpp
{{#include ../../examples/freeze.h:card}}
```

One row is new, `Backing`: what a caller must supply. The notebook measures the limits.

**The seam.** The loop's last frame and its first are neighbours where it wraps. A tone
of 50 frames a period looped over 100 frames steps by at most 0.1253 a frame, inside
the tone's own largest step, 0.1256. Looped over 90 frames it steps by 0.4693 once a
turn.

![Over 400 frames after a freeze, a tone of 50 frames a period looped over 100 frames is a smooth sine throughout; looped over 90 frames it steps once a turn, every 90 frames, where the loop's last frame meets its first.](figures/freeze/seam.svg)

**The fold.** A read moving at a speed past 1 skips frames, and nothing filters ahead of
it. A tone at 0.3 cycles a frame played at a speed of 2 lands at 0.6 and folds to 0.4,
with all of its power there. At 1.5 it lands at 0.45, under the fold, but every other
read is between two frames, where the cubic errs on a tone so high: 0.9850 of its power
is at 0.45.

**Frozen, it never rests.** Its tail is 0 frames, so a flush writes nothing of the
loop, and a NaN that went into the line is in every turn.

## The battery

```cpp
{{#include ../../examples/freeze_battery.cpp:battery}}
```

The generic tests are the first chapter's four, run frozen and not, at three speeds.
The harness gives the stage its backing, filled with a byte of the test's, so
`reset_ignores_storage` covers the line too. And `splitting_is_bit_exact` shows the
read point carried across calls whole.

```cpp
{{#include ../../examples/freeze_battery.cpp:card_tests}}
```

These are the card, line by line. `EveryTimeIsHeldToTheLine` is the hold's test: a
design far longer than the line, set without a reset, then a speed that is not a number.

The line's card is on the page of [`line.h`](api/line_8h.html), a backing's rules on
the pages of [the stage contract](api/stage_contract.html) and
[the chain contract](api/chain_contract.html), and the words are in the
[glossary](glossary.md).

[Its notebook](https://github.com/tap/catenae/blob/main/notebooks/freeze.ipynb) measures this page's numbers again, on the shipping code.
