<!-- Copyright 2026 Timothy Place -->

# Storage the caller supplies, and a delay set at run time: its design

**Status: a first draft, of 2026-12-16, written over the maintainer's sixteen answers of the same
day, its numbers measured on its sketch the same day. Nothing in the library has changed.** This is
the design that answers the trial's T5 (`trial/README.md`): a delay's longest time is a template
argument, `MaxFrames`, and the first effect ported, TapTools' delay, needs it not to be. `PLAN.md`
section 13 defers "a delay whose length is set at run time" under D43, and "a delay's time at signal
rate, which waits on the delay whose length is set at run time". T5 is the one finding of the trial
that neither D61 nor D62 decided.

Section 1 is what the maintainer settled on 2026-12-16, M1 to M16. Sections 2 to 7 are the
design, each choice the maintainer made marked with its row, as (M3). Section 8 says what is
open, section 9 what the draft decides that no answer covers, and sections 10 to 12 the pull
requests, what would stop the work, and what this design has not done. Where this document and
`PLAN.md` disagree, `PLAN.md` is right.

It is written over `main` at `893ec57`, the key's third part landed. Its numbers come from a
throwaway sketch, `docs/sketches/caller_storage/`, whose `README.md` gives every command in full,
in the manner of `docs/sketches/key/`: the stage over the library as it is, counted on the M4 with
and without its FPU, the M33, the M55 and Hexagon, and a prototype of the contract
(`backing.patch`) through which the library's chain holds it. A number below names the program
that prints it.

## 1. What was settled on 2026-12-16

M1 to M8 were answered before anything was written, M9 to M12 to the questions the first eight
raised, and M13 to M16 to the four the draft put to the maintainer, each as recommended. Two are the
maintainer's own over the recommendation: M7 and M10.

| Row | What was settled |
|---|---|
| M1 | A line whose length is known only at run time lives in storage the caller supplies, which the stage's *state* views: a pointer and a length in the state, into a static array, an arena or any memory the caller owns. The chain's reset takes it, named by the stage it belongs to, as a control is named at a call. A copy of such a state shares its line, and a trait says so, as `holds_view` says it of a configuration. |
| M2 | The design holds the longest time, in frames, beside the time itself. The caller supplies what the design says it needs for one state, and the reset that binds it checks its length at the boundary. Latency and tail stay true, being the design's. A later design whose longest passes the storage bound is refused at the audit level and its time is clamped to what is bound. |
| M3 | Storage the caller supplies is a contract any stage may use, and the delay is its first user. A look-ahead limiter, a reverb or a `parallel` that aligns at run time could follow, each by a decision of its own. |
| M4 | The first stage over it is a delay with a fractional time, read by an interpolator from the literature, its time changed smoothly to a new design. Feedback and a wet and dry mix are not in it. Its time at signal rate is a later part, needing a unit D61 does not have. |
| M5 | `float` and `double` first; q15, q31 and Q4.27 a later part, an interpolated read in fixed point being new numeric design (D47). |
| M6 | How it reads between frames is a template argument: truncated (whole frames, a copy), linear, and 4-point, 3rd-order Hermite (Laakso, Välimäki, Karjalainen and Laine, 1996), Hermite the default. |
| M7 | A change of time is a crossfade of two reads, the old time and the new read together and crossfaded over the design's length: no pitch bend while it runs. *The maintainer's own choice over the recommendation, which was a glide of the read point.* |
| M8 | The design goes as the oscillator's and the key's did: this document over a sketch counted on the Cortex-M keys and Hexagon, an audit, the maintainer's choices on its record, then the decision, numbered when it lands, and its work as pull requests. |
| M9 | The delay has no feedback: its output is its input, late, and its card says that an echo that repeats cannot be built from it, a chain having no cycles. The echo is the next design, begun as soon as this one is done, and when its time changes it will scrub as a tape loop does, its pitch moving with the read point. |
| M10 | A design set while a crossfade runs is faded in at once: the running crossfade's blend is held as one side and the new time faded in, three reads while it lasts. *The maintainer's own choice over the recommendation, which was to take the new design up when the running fade ends.* |
| M11 | The crossfade is linear, its two gains summing to 1. |
| M12 | `planar_section` and `oversample` refuse a stage whose state views the caller's storage, as they refused a control at first, each with its own message. A later change may let them carry it. |
| M13 | The word is *backing*: `backing<Stage>(values)` at the chain's reset, `backing_value`, `backing_size()` and `check::backing_length`. A glossary row comes with it. |
| M14 | The stage is `delay_line<S, Ch, Read>`, beside the fixed `delay<S, Ch, Frames>`. |
| M15 | A design set while three reads run is taken up when the third read's fade ends, so a stage never holds more than three reads. |
| M16 | The trial's delay stays until the echo lands, its feedback, DC blocker and comparison with TapTools being the echo's evidence; `trial/` goes with it then. |

## 2. Scope, sources, and what the work changes

### 2.1 Scope

In:

- the *backing* (M13): storage the caller supplies for one state of
  one stage, which that state views; what a stage declares to take one, the chain's reset that
  binds it, its checks, the holders that carry it and those that refuse it, and the C ABI's form
  (section 3);
- `delay_line<S, Ch, Read>` (M14), a delay whose time and longest time
  are numbers of its design, in `float` and `double` (section 4);
- fixed point for the delay, as a later part (section 5);
- the harness's checks, the ratchet's rows, the probe, the example, the C ABI's rows, the notebook
  and the guide's page (section 6).

Out, each named where it is deferred:

- feedback, the echo, and its scrubbing time (M9): the next design;
- the delay's time at signal rate (M4): it needs a unit of time beside D61's four, and with a
  crossfade (M7) a moving time is no longer a moving read point, so it belongs with the echo's
  glide rather than with this stage (section 12);
- a `parallel` that aligns its arms at run time (D43): a user of the backing, by a decision of its
  own (M3);
- `planar_section` and `oversample` carrying a backing (M12);
- `multitap`, which the trial left out too.

### 2.2 Sources

- The interpolators: T. I. Laakso, V. Välimäki, M. Karjalainen and U. K. Laine, "Splitting the
  Unit Delay", IEEE Signal Processing Magazine 13(1), 1996, the 4-point, 3rd-order Hermite
  interpolator among them, which TapTools' delay reads with (`trial/taptools/delay_line.h`).
- The crossfade of two reads and its linear law need nothing beyond their definitions: two reads
  of one line, weighted by gains that sum to 1. The draft cites no published treatment of
  crossfading a delay's taps yet; the sketch will cite one if it finds one, and the audit is asked
  to look.
- The library itself: D34, D37, D49, D50 and section 9.7 (where memory is), `table_view.h` and
  `holds_view` (a configuration that views storage it does not own), `async_bank.h` (a design
  made into the caller's table), and the control and key entries of `chain.h` (a value given at
  the chain's call, named by its stage), which the backing's reset follows.

### 2.3 What the work changes

A stage's state has until now been all it remembers: a plain aggregate the chain lays out, whose
size is a constant of its type (D34, D49). The backing keeps that, and adds one thing a state may
hold: a view of memory the caller owns, bound at reset. So a state stays a plain, trivially
copyable aggregate with no constructor; all zero still means not yet reset, a null view among
it; and the chain still resets every stage's part in place. What is new is that a stage with a
backing cannot be reset without it, so the chain's reset takes it, and that a copy of such a
state is not an independent instance.

## 3. The backing

### 3.1 What a stage declares

A stage that takes a backing declares the type of one of its values and how many it needs:

```cpp
using backing_value = storage_t<S>;                // what one value of its backing is
std::size_t backing_size() const noexcept;         // the values one state needs, from its design
void reset(state& st, span<backing_value> backing) const noexcept;  // binds and brings to rest
```

The traits read `backing_value`: a stage without one takes no backing, the one member whose
absence is read, as a stage without `controls` takes no control (D10's exception, stated as one).
A stage with one has `reset(state&, span<backing_value>)` and neither `reset(state&)` nor
`rests_at_zero`, so a chain that knows nothing of backings does not compile around it, as a stage
with controls has no `run` of four arguments. `stage_traits<T>::has_backing` says whether a stage
takes one. A stage's `reset` with a backing writes the view into its state and brings the
backing's values to rest, in a delay's case zero; the cost is the backing's length once, at reset,
off the audio path.

`backing_size()` is a member of the configuration and not of the type, since what it counts comes
from the design (M2): a delay's is its longest time plus the read's reach, times its channels
(section 4.2).

### 3.2 The chain's reset

A chain that holds a stage with a backing has a reset that takes each, named by the stage it
belongs to, by its type or its name, in any order:

```cpp
CATENAE_CONSTINIT static float s_line[2 * 96'003]; // stereo, 2 s at 48 kHz and the read's reach
echo_chain.reset(memory.state, catenae::backing<slapback>(s_line));
```

`backing<Stage>(values)` takes any container a span views, as `control` and `key` do, and its
values are writable. A chain with no backing keeps `reset(state&)`; a chain with one has no
`reset(state&)`, so a backing cannot be forgotten. The refusals follow the control's eight and
the key's, each printing alone in a backing's words: one missing, one extra, one given twice, one
naming a stage without a backing, one of another value type, one given as a bare span with no
stage, one naming a stage the chain has two of, and a const container or a temporary one. The
prototype prints one message for each (`refusals.sh`, 16 cases with the traits' and the holders',
16 messages). A temporary container is refused because the state would view it after it is
freed; a `span` given by value is a view of the caller's values and is taken, which the
prototype first refused with the rest (the sketch's finding 6).

### 3.3 Its length, and the checks

A backing's length is in no type, so the chain's reset checks it at the boundary: at least
`backing_size()` values, or the handler with `check::backing_length`, code 12. A longer backing is
taken, its first `backing_size()` values used. At the audit level the reset also checks that no two
backings of one chain overlap, and that none overlaps the state, which the boundary cannot see
cheaply. These are run-time checks where a caller's memory enters, which D27 allows, and nothing
is checked per call.

### 3.4 A state that views its backing

A state with a backing is still trivially copyable, standard-layout and free of constructors
(D49), and all-zero storage is still "not yet reset": its view is null, and the audit level's
`ready` word catches a call before reset as it does today. What changes is what a copy means. A
copy of a state that views a backing is a second view of one line; running both corrupts both. So
`views_backing<State>` is true for such a state, a chain composes it, and the card says it: a
state with a backing is not copied to make a second instance. A second instance is a second state
reset with a second backing. No check can see a copy (D49 keeps states trivially copyable), so it
is an assumption of use (AOU, numbered when it lands), and the generic harness, which copies
states, is taught to reset each copy with a backing of its own (section 6.1).

D42's fan-out still works: one mono configuration over as many states as there are channels, each
reset with its own backing.

### 3.5 A design set later

The configuration is shared by every state it serves (D34), and `set_design` cannot fail. So a
design set between calls cannot ask any state for more backing than it was bound with. By M2 the
design's longest time is fixed while a state lives: a stage records in its state the length it was
bound with, and a design whose `backing_size()` passes it is refused at the audit level
(`check::backing_outgrown`, an audit check, numbered with the others) and, at the boundary level,
its time is clamped to what the state holds. A longer delay is a reset with a longer backing.

### 3.6 Holders

`named` and `steady` carry a backing to the stage inside them, as they carry a control. `parallel`
carries its arms' backings (section 9, D2): a delay set at run time in one arm of a dry and wet
pair is the commonest use, and an arm with a `delay_line` has no exact latency, so the pair is
`parallel<A, B, align::by_caller>` (D43). `planar_section` and `oversample` refuse it, each with its
own message (M12). `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a generator
refuse it too, as they refuse a control or a key.

A holder publishes its members' backings as a list, as it publishes their controls, and has a
trusted reset that takes every backing of its chain's call, each member taking the ones that name
its stages; the chain's own reset checks the call and then calls it. `named` carries its stage's
by inheritance, a stage or a chain. In the prototype, the delay gives the same bits bare as inside
a chain, by its type or a name, inside `steady`, on an arm of `parallel` and in a named chain
inside a chain (`chain_check`). Two things it found: `oversample` is a chain of three stages, so it
inherited a chain's carrying and needs its refusal written (finding 7); and `chain(inner)` flattens
a chain into its stages, so a chain inside a chain is a stage of its own only under a name or a
chunk of its own (finding 8).

### 3.7 The C ABI

A manifest row whose chain holds a backing is a kind of its own. Its `init` takes, after the state,
each backing's pointer and count in the order the row lists them, and returns
`CATENAE_C_BACKING_LENGTH` (12) for one that is short; and the row exports
`catenae_c_<name>_backing_size(configuration, configuration_size, index)`, since the length is the
configuration's (D45: storage the caller supplies, its size a function the ABI exports).

## 4. `delay_line`

### 4.1 Its type

```cpp
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite>
class delay_line;   // S: float or double first (M5); Read: truncated, linear or hermite (M6)
```

Ports `port<S, Ch>` in and out, 1:1, in place, input group 1. Configured by a
`delay_line_design<S>`, made by `from_spec()` from a `delay_line_spec<S>`:

| Member | What it is |
|---|---|
| `frames` | the whole frames of the time, a `std::uint32_t` |
| `fraction` | the time's fraction of a frame, in `S`, on [0, 1); 0 for a truncated read |
| `longest_frames` | the longest whole time this design's states are bound for (M2) |
| `fade_frames` | how long a crossfade to a new time lasts; 0 jumps at the next call |

The spec is in frames, as every spec in the library is (the glossary: a time is counted in
frames), and in the stage's own type, not `double`, so a `float` image that designs a delay at run
time links no software double (D36's gate, as `svf`'s designer works in `float`). A host that
holds milliseconds turns them into frames at its rate; that is one multiply, the host's. `from_spec`
refuses a time past `longest_frames`, a fraction outside [0, 1) or not a number, and a time below
the read's least (section 4.3), each with its status.

### 4.2 Its line

The state holds the view of its backing, the length it was bound with, the frame it writes next,
and its reads (section 4.4). The line is circular, frame-interleaved, `Ch` values a frame, and
holds `longest_frames` plus the read's reach: 1 frame for a truncated read, 2 for a linear and 3
for Hermite's, since each frame is written before it is read, so a time of 0 reads the frame just
written. `backing_size()` is that many frames times `Ch`. Two seconds of stereo at 48 kHz with
Hermite's read is 2 x 96,003 values, 768,024 bytes in `float`: the same line `MaxFrames` would have
bought, now sized when the rate is known rather than for the highest rate the type allows.

### 4.3 Its reads

A read at a time of `d` whole frames and a fraction `f` is the input `d + f` frames ago:

- truncated: `x[n - d]`, a copy, bit for bit in every format; the least time 0;
- linear: `(1 - f) x[n - d] + f x[n - d - 1]`; the least time 0;
- Hermite: the 4-point, 3rd-order interpolator over `x[n - d + 1]` to `x[n - d - 2]`; the least
  time 1 frame, since its first point is one frame later than the time it reads.

Since a change of time is a crossfade (M7) and never a moving read point, a read's fraction is
fixed for as long as the read lives, so its interpolator is a fixed filter: the designer computes
its two or four weights once, from `f`, and a frame's read is two or four multiplies and adds per
channel. The draft takes the weights' form over the Horner form TapTools evaluates each frame
(section 9, D1): it costs less on every key, Hermite at rest 71.3 instructions a stereo frame on
the M4F against the Horner form's 104.3, 582.2 against 1460.6 on the M4 with no FPU, 25.6 packets
against 27.2 on Hexagon (`table.py`, 1), and the two differ by at most 9.537e-07 in `float`
(`measure weights`). A truncated read is the fixed `delay` bit for bit (`host_check`, and the same
checksum on every key), and Hermite at a fraction of 0 is the truncated read bit for bit.

### 4.4 Its crossfade

The state holds up to three reads, each its whole frames and its weights:

- **At rest**, one read, `A`, whose time is the design's.
- **A crossfade**: at the top of a call the stage compares its design's time with the time it
  holds last; where they differ it starts a read `B` at the new time and crossfades from `A` to
  `B` over the design's `fade_frames`, the new read's gain `k / L` on frame `k` and the old one's
  `1 - k / L`, computed from the frame's count and not accumulated, as `ramped_biquad`'s rows are,
  and exactly 1 and 0 on its last frame (M11). Then `B` is the rest.
- **A design set while it runs** (M10): the running blend, `(1 - w) A + w B` with `w` held where it
  stands, is one side, and a third read `C` is faded in against it at once over the new design's
  `fade_frames`. When it ends, `C` is the rest and `A` and `B` are dropped.
- **A design set while three reads run** is taken up when the third read's fade ends, so a stage
  never holds more than three reads (M15).

A fade of 0 frames is a jump at the next call, a click on a live signal, which the card says.

### 4.5 Latency, tail and residue

Its latency is the design's time, `frames + fraction`, nominal, with no deviation; it is not a
constant of its type, so `has_exact_latency` is false and `parallel` aligns it by hand (D43). While
a crossfade runs the output is two or three times at once and has no single latency, a Limit on
the card. Its tail is the design's `longest_frames` plus the read's reach, which covers every read
the state can hold, since a design's longest is fixed while the state lives (section 3.5); its
practical tail is the design's time plus its fade. A delay adds nothing to a silence, so its
residue is 0.

### 4.6 The limits its card states

- A crossfade between two times of one signal is a comb filter while it lasts, its notches set by
  the two times' difference: at its middle the linear law leaves two uncorrelated reads 3 dB down,
  -2.99 dB over the middle 256 frames of a fade of 4096 on noise, and two in opposite phase
  cancel, a tone whose two reads are half its period apart falling to 7.94e-05 at the fade's
  middle (`measure fade`).
- A fade of 0 frames clicks.
- An interpolated read is a low-pass at most fractions. At a fraction of 0.5, linear's response is
  -0.108, -0.688, -3.010, -8.343 and -16.113 dB at 0.1, 0.25, 0.5, 0.75 and 0.9 of Nyquist, and
  Hermite's -0.002, -0.074, -1.072, -5.256 and -12.663 dB, each from its weights and the same,
  within 0.001 dB, measured on the stage (`measure response`).
- A value that is not finite spoils the frames that read it: one frame for a truncated read, two
  for linear, four for Hermite, and twice that while a crossfade reads it through two times
  (`measure nan`).
- A copy of its state is not a second delay (section 3.4).
- It has no feedback (M9).

### 4.7 What it costs

Instructions a frame (packets on Hexagon), the mean over 200 calls of 64 frames, stereo `float`
unless it says mono, a time of 4800 frames and 0.37 (`table.py`, 1 and 2):

| | M4 | M4F | M33 | M55 | Hexagon |
|---|---|---|---|---|---|
| the library's `delay<float, 2, 4800>` | 21.2 | 18.2 | 19.2 | 15.2 | 4.1 |
| truncated, at rest | 24.0 | 29.5 | 28.4 | 28.5 | 9.7 |
| linear, at rest | 293.2 | 50.4 | 50.3 | 55.8 | 18.6 |
| Hermite, at rest | 582.2 | 71.3 | 71.3 | 73.1 | 25.6 |
| Hermite, at rest, mono | 296.8 | 39.6 | 39.6 | 39.6 | 16.7 |
| the trial's `delay_line`, Hermite | 2852.3 | 323.2 | 264.8 | 266.8 | 452.2 |
| truncated, two reads | 377.1 | 53.1 | 53.1 | 53.1 | 22.1 |
| truncated, three reads | 583.0 | 64.8 | 63.8 | 68.8 | 27.7 |
| linear, two reads | 937.0 | 103.2 | 101.1 | 106.1 | 35.7 |
| linear, three reads | 1414.5 | 174.1 | 169.1 | 174.1 | 52.8 |
| Hermite, two reads | 1559.9 | 154.5 | 159.4 | 155.4 | 54.9 |
| Hermite, three reads | 2286.4 | 217.4 | 219.3 | 215.3 | 106.0 |
| Hermite, three reads, mono | 1194.9 | 112.1 | 112.1 | 114.2 | 45.9 |

The M4 is the M4 with no FPU, whose `float` is software. A truncated read costs about 1.6 times the
fixed delay on the M4F, whose line is a constant of its type. Hermite at rest is 3.9 times the fixed
delay there and a crossfade doubles it; a third read costs about 1.4 times two, the worst call of
three reads 218.6 instructions a frame against 155.4 for two (`table.py`, 3). The trial's delay
costs 4.5 times the sketch's Hermite at rest on the M4F and 17.7 times on Hexagon: each frame of
each channel it takes a `floor`, wraps four indices by two integer remainders each, which Hexagon
has no instruction for, and evaluates the Horner form (the sketch's finding 3). The reset of a
stereo backing of 2 s at 48 kHz, 192,006 values, is 240,135 instructions on the M4F and 600,162
packets on Hexagon, 1.25 and 3.13 a value (`table.py`, 4), once and off the audio path; the stage
would write its zeros with `std::memset`, which the sketch does not.

## 5. Fixed point

A later part (M5). A truncated read is a copy in every format today. A linear or Hermite read in
q15, q31 or Q4.27 is a fixed filter of two or four weights whose sum is 1, so it takes the FIR
kernel's form: weights in the coefficient format of `sample_traits`, one rounding, saturating at
the rail where Hermite's overshoot passes full scale. The crossfade's gains in Q0.32 sum to the
format's 1 exactly, as the leveler's means are stepped. Its design is the later part's, with its
own measured floor against `double`.

## 6. The harness, the C ABI and the pages

### 6.1 The battery

The generic harness's checks (`reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`,
`chunking_is_bit_exact`, `splitting_is_bit_exact`) gain a form that takes a backing for each state
they make, since a state with a backing cannot be reset without one; a fixture stage with a
backing, and a broken fixture for each new check, in `tests/fixtures/`. The delay's own battery:
every read against its definition in long double; a truncated read bit for bit against the fixed
`delay`; the crossfade's gains on every frame; a design set mid-fade and mid-third-fade; the
backing's checks, each through the trap; the card's limits.

### 6.2 The ratchet, the probes and the link gate

Rows for each read at rest and in a crossfade, in `float`, at 2 channels, and the designer's
`callmax`; a probe set with `link_gate.DelayLineImageHasNoSoftwareDouble`, its designs made at run
time in `float`.

### 6.3 The C ABI, the example, the notebook and the guide's page

The example is TapTools' case: a slapback whose time a host sets in milliseconds at a rate it
learns at run time, its backing sized for two seconds at that rate, in a dry and wet pair through
`parallel`. The C ABI gains its section and the new kind of row (section 3.7), the notebook
measures the reads' responses and the crossfade's comb, and the guide's page, written by a Fable
agent (D53), says where the line is and who owns it.

## 7. What this decision rewords

- **D34** and **D49**: a state may view storage the caller supplies; such a stage resets with it.
- **D27**: a reset that takes a backing checks its length at the boundary, and at audit its overlap.
- **D37**: storage the caller supplies serves a state as well as a table design.
- **D42**: the fan-out's states each take their own backing.
- **D43**: "a delay whose length is set at run time" is this; `parallel` carries a backing.
- **D45**: the C ABI's init takes each backing, and its size is an exported function.
- **D50**: a chain with a backing has a reset that takes it, and none without.
- **Section 9.7**: the table's fourth row gains the state's case beside the FFT plan's.
- **Section 13**: the run-time delay leaves the list; the delay's time at signal rate stays, now
  waiting on the echo (M9).
- **`trial/README.md`**: T5 decided.

## 8. Questions for the maintainer

None is open. The four the draft put to the maintainer are M13 to M16.

## 9. What the draft decides that no answer covers

- **D1.** A read's interpolator is a fixed filter whose weights the designer computes once.
- **D2.** `parallel` carries its arms' backings, so a delay set at run time can sit in an arm.
- **D3.** The spec is in frames and in the stage's type, a fraction in `S` beside whole frames, so
  a `float` designer links no software double.
- **D4.** The line is written before it is read, so a truncated or linear read's least time is 0
  frames and Hermite's 1.
- **D5.** A design's longest is fixed while its states live; a longer one is a reset (section 3.5).

## 10. Pull requests

1. **The contract.** `backing_value`, `backing_size()` and the reset that takes one in the stage
   traits; `backing<Stage>(values)` and the chain's reset with its refusals; `check::backing_length`
   and the audit's overlap; `named`, `steady` and `parallel` carrying it and the others refusing;
   `views_backing`; the harness's forms; fixtures, compile-fail cases, requirements and the
   contract page's section.
2. **`delay_line` in `float` and `double`.** The stage and its designer, its battery in an image of
   its own, its requirements, the ratchet's rows and the probe.
3. **The pages.** The example, the C ABI's section and its new kind of row, the notebook and the
   guide's page.
4. **Fixed point.** q15, q31 and Q4.27, by a design of section 5's.

## 11. What would stop the work

- If a state that views its backing cannot keep D49's form (trivially copyable, all zero not yet
  reset) under some holder, the work stops and reports it.
- If the three-read fade costs more on the M4F than the maintainer will accept beside the two-read
  one, the counts go to the maintainer before the stage is written. They are section 4.7's: 217.4
  instructions a stereo frame against 154.5, and 71.3 at rest.
- If `parallel` cannot carry a backing without changing its latency contract, D2 goes back to the
  maintainer. The prototype carries one with no change to it (section 3.6).

## 12. What this design has not done

- The echo (M9): feedback through a DC blocker, a wet and dry mix inside the stage, and a time that
  scrubs as a tape loop does. Its glide is the natural home of a time at signal rate, which this
  delay's crossfade (M7) does not give.
- The delay's time at signal rate, and the unit of time it needs.
- A `parallel` that aligns at run time, a look-ahead limiter or a reverb over a backing (M3).
- Fixed point (M5), and `multitap`.
- The audit level's checks: the overlap of backings and `check::backing_outgrown` are named in the
  prototype and not written, and the C ABI's kind of row is not prototyped.
