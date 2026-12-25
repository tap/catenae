<!-- Copyright 2026 Timothy Place -->

# Storage the caller supplies, and a delay set at run time: its design

**Status: decided on 2026-12-16, as D67, numbered when it lands (D66 being CB's, the dynamics'
breakout, which reached `main` first); its work is the milestone CL,
whose row in `PLAN.md` lists its pull requests. It was revised the same day by the maintainer's
choices on its audit (M17 to M25) and by every finding of that audit, its numbers measured again
on its sketch. Nothing in the library has changed yet.** This is the design that answers the trial's T5 (`docs/trial.md`): a
delay's longest time is a template argument, `MaxFrames`, and the first effect ported, TapTools'
delay, needs it not to be. `PLAN.md` section 13 defers "a delay whose length is set at run time"
under D43, and "a delay's time at signal rate, which waits on the delay whose length is set at run
time". T5 is the one finding of the trial that neither D61 nor D62 decided.

Section 1 is what the maintainer settled on 2026-12-16, M1 to M25. Sections 2 to 7 are the
design, each choice the maintainer made marked with its row, as (M3). Section 8 says what is
open, section 9 what the draft decides that no answer covers, and sections 10 to 12 the pull
requests, what would stop the work, and what this design has not done. Where this document and
`PLAN.md` disagree, `PLAN.md` is right. The audit is `docs/audits/2026-12-16-caller-storage-design.md`,
and what was done for each of its findings is `docs/audits/2026-12-16-caller-storage-design-response.md`.

It is written over `main` at `893ec57`, the key's third part landed. Its numbers come from a
throwaway sketch, `docs/sketches/caller_storage/`, whose `README.md` gives every command in full,
in the manner of `docs/sketches/key/`: the stage over the library as it is, counted on the M4 with
and without its FPU, the M33, the M55 and Hexagon, and a prototype of the contract
(`backing.patch`) through which the library's chain holds it. A number below names the program
that prints it.

## 1. What was settled on 2026-12-16

M1 to M8 were answered before anything was written, M9 to M12 to the questions the first eight
raised, and M13 to M16 to the four the draft put to the maintainer, each as recommended. Two are the
maintainer's own over the recommendation: M7 and M10. M17 to M25 are the nine choices of the
audit's record (its Q1 to Q9), each taken as recommended. M26 to M29, the fixed-point part's
(section 5), were answered on 2026-12-17 over the model `docs/sketches/delay_line_fixed/model.py`,
each as recommended.

| Row | What was settled |
|---|---|
| M1 | A line whose length is known only at run time lives in storage the caller supplies, which the stage's *state* views: a pointer and a length in the state, into a static array, an arena or any memory the caller owns. The chain's reset takes it, named by the stage it belongs to, as a control is named at a call. A copy of such a state shares its line, and a trait says so, as `holds_view` says it of a configuration. |
| M2 | The design holds the longest time, in frames, beside the time itself. The caller supplies what the design says it needs for one state, and the reset that binds it checks its length at the boundary. Latency and tail stay true, being the design's. A later design whose longest passes the storage bound is refused at the audit level and its time is clamped to what is bound. |
| M3 | Storage the caller supplies is a contract any stage may use, and the delay is its first user. A look-ahead limiter, a reverb or a `parallel` that aligns at run time could follow, each by a decision of its own. |
| M4 | The first stage over it is a delay with a fractional time, read by an interpolator from the literature, its time changed smoothly to a new design. Feedback and a wet and dry mix are not in it. Its time at signal rate is a later part, needing a unit D61 does not have. (M20 moves that part to the echo.) |
| M5 | `float` and `double` first; q15, q31 and Q4.27 a later part, an interpolated read in fixed point being new numeric design (D47). |
| M6 | How it reads between frames is a template argument: truncated (whole frames, a copy), linear, and 4-point, 3rd-order Hermite (Laakso, Välimäki, Karjalainen and Laine, 1996), Hermite the default. (The audit found the Hermite read's weights to be Keys' cubic convolution at a = -1/2; section 2.2 cites it.) |
| M7 | A change of time is a crossfade of two reads, the old time and the new read together and crossfaded over the design's length: no pitch bend while it runs. *The maintainer's own choice over the recommendation, which was a glide of the read point.* |
| M8 | The design goes as the oscillator's and the key's did: this document over a sketch counted on the Cortex-M keys and Hexagon, an audit, the maintainer's choices on its record, then the decision, numbered when it lands (D66), and its work as pull requests. |
| M9 | The delay has no feedback: its output is its input, late, and its card says that an echo that repeats cannot be built from it, a chain having no cycles. The echo is the next design, begun as soon as this one is done, and when its time changes it will scrub as a tape loop does, its pitch moving with the read point. |
| M10 | A design set while a crossfade runs is faded in at once: the running crossfade's blend is held as one side and the new time faded in, three reads while it lasts. *The maintainer's own choice over the recommendation, which was to take the new design up when the running fade ends.* |
| M11 | The crossfade is linear, its two gains summing to 1. |
| M12 | `planar_section` and `oversample` refuse a stage whose state views the caller's storage, as they refused a control at first, each with its own message. A later change may let them carry it. |
| M13 | The word is *backing*: `backing<Stage>(values)` at the chain's reset, `backing_value`, `backing_size()` and `check::backing_length`. A glossary row comes with it. |
| M14 | The stage is `delay_line<S, Ch, Read>`, beside the fixed `delay<S, Ch, Frames>`. |
| M15 | A design set while three reads run is taken up when the third read's fade ends, so a stage never holds more than three reads. |
| M16 | The trial's delay stays until the echo lands, its feedback, DC blocker and comparison with TapTools being the echo's evidence; `trial/` goes with it then. |
| M17 | A state's longest is fixed while it is bound. A design whose `longest_frames` is not the one its state was bound with is the caller's broken precondition: refused at the audit level by M18's check, and at the boundary level a Limit on the card, the tails and the latency holding only while it is the same. A longer or shorter line is a reset with a backing of its size. |
| M18 | The audit check of a design against its backing is the chain's. At the audit level the chain's reset records in the chain's own state the `backing_size()` each stage with a backing was bound with, and each call compares it with that stage's design. A stage writes nothing for it, so an author outside the library meets M2 with no `detail` name. The boundary level's clamp stays the stage's. |
| M19 | The practical tail is the exact tail, `longest_frames` plus the read's reach. A caller who knows its delay is at rest flushes fewer frames. |
| M20 | The delay's time at signal rate waits on the echo, and M4's later part becomes the echo's: a crossfaded time is not a moving read point, and the echo's tape-loop scrubbing (M9) is one. |
| M21 | `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a generator refuse a backing at first, each in a backing's words beside its refusal of a control and a key. Carrying one through `feeding` and `fed_by` is a later change. |
| M22 | What holds stages publishes `backing_sizes()`, an array in the order of `backings`. A caller sizes each backing from the chain alone, the C ABI's size function reads it, and the harness's driver allocates from it and drives a holder. |
| M23 | Hermite at a fraction of 0 is claimed equal to the truncated read only for finite input other than -0; the kernel stays one. |
| M24 | The crossfade is written `a + g·(b - a)`, with `g = k·(1/L)` stated as the form and exactly `b` on the fade's last frame. A constant passes a crossfade unchanged. |
| M25 | The designer reports the latency's deviation as the largest departure of the read's group delay from the nominal, over stated points up to half of Nyquist; the card states the band, and that above it the departure is larger. |
| M26 | In q15, q31 and Q4.27 a spec's `fraction` is a `std::uint32_t` counting 2^-32 frames (Q0.32): the designer works in integers alone, links no `float`, and makes the same weights on every target. |
| M27 | A fixed-point read's weights are made by integer arithmetic from that fraction and rounded once to Q1.30, the largest adjusted so they sum to exactly 1.0. A design made in `float` was measured 38 dB worse in q31 and 24 dB worse in Q4.27. |
| M28 | Every fixed format's weights are Q1.30 and its products are summed exactly in an `int64`, q15's too, where section 5's first wording named `sample_traits`' Q1.14: q15 reaches its own rounding floor. |
| M29 | A fixed-point fade rounds once: the reads' sums are faded where they stand and the result is rounded and saturated, so a Hermite read past the rail is clipped only at the output. |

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
- the delay's time at signal rate (M20): the echo's, whose read point moves as a tape loop's does;
  it needs a unit of time beside D61's four, which the echo's design will name;
- a `parallel` that aligns its arms at run time (D43): a user of the backing, by a decision of its
  own (M3);
- `planar_section` and `oversample` carrying a backing (M12), and `feeding` and `fed_by` (M21);
- a holder written outside the library (section 3.6);
- `multitap`, which the trial left out too.

### 2.2 Sources

- The Hermite read: R. G. Keys, "Cubic convolution interpolation for digital image processing",
  IEEE Transactions on Acoustics, Speech and Signal Processing 29(6), 1981, its kernel at
  a = -1/2, which is the spline of E. Catmull and R. Rom, "A class of local interpolating
  splines", in *Computer Aided Geometric Design*, Academic Press, 1974: a cubic Hermite segment
  whose tangents are central differences. The sketch's weights are Keys' kernel at a = -1/2 to
  2.23e-15 over 1000 fractions in `double` (the audit's `lead_stage keys`). TapTools' delay reads
  with the same cubic (`trial/taptools/delay_line.h`), and calls it Hermite, as the library will.
- The linear read and the framing of a fractional delay: T. I. Laakso, V. Välimäki, M.
  Karjalainen and U. K. Laine, "Splitting the Unit Delay", IEEE Signal Processing Magazine 13(1),
  1996, linear interpolation as first-order Lagrange. M6 cited it for the Hermite read; neither
  the author nor the audit's reviewers could read the paper, so that citation is checked against
  Keys and not against it, and Välimäki's thesis (below), the survey's groundwork, treats its
  4-point interpolators as third-order Lagrange, piecewise parabolic and splines, the word
  "Hermite" appearing nowhere in its chapter 3.
- The crossfade: V. Välimäki, *Discrete-Time Modeling of Acoustic Tubes Using Fractional Delay
  Filters*, doctoral thesis, Helsinki University of Technology, 1995, section 3.5.4, "Transient
  Elimination Methods for Time-Varying Recursive Filters": two copies of a time-varying filter fed
  one input, their outputs cross-faded, "e.g., using linear interpolation"; and three or four
  filters where the parameter moves through a space, citing Jot et al. 1995. M7's two reads and
  M11's linear law are that method. M10's third read, begun against a running blend, is this
  design's own extension of it.
- Prior art: D. A. Jaffe and J. O. Smith III, US patent 5,781,461, "Digital signal processing
  system and method for generating musical legato using multitap delay line with crossfader",
  filed 1996, granted 1998, whose abstract names "a crossfader that crossfades between the
  outputs of the two readers". Google's page lists it as "Expired - Fee Related", a label and not
  a legal finding: its status is confirmed before the stage lands (section 11). Filed in 1996, after
  8 June 1995, its term ran at most 20 years from its filing (35 U.S.C. 154(a)(2)), so it ended in
  2016 at the latest, fees paid or not; on that the stage was written (2026-12-16), which the
  maintainer may overrule.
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

The traits read `backing_value`: a stage without one takes no backing. That reads a member's
absence, so D10 gains a third stated exception beside a control (D61) and a key (D65)
(section 7). A stage with one has `reset(state&, span<backing_value>)` and neither
`reset(state&)` nor `rests_at_zero`, so a chain that knows nothing of backings does not compile
around it, as a stage with controls has no `run` of four arguments. The traits publish, for any
stage and for what holds stages:

- `backings`, a `backing_list` of `backing_at<Stage, Value>`, one for each stage with a backing
  the type holds, in order, as `controls` lists control ports;
- `has_backing`, whether that list is not empty;
- `owns_backing`, whether the type itself declares `backing_value`, as against holding a stage
  that does.

These are the trait M1 asks for: a state that views a backing is the state of a type whose
`has_backing` is true. They are keyed on the stage, as `has_controls` and `has_key` are; a trait
on a state type cannot be composed for a chain, whose state is a nested type a partial
specialization cannot deduce. A stage's `reset` with a backing writes the view into its state and
brings the backing's values to rest, in a delay's case zero; the cost is the backing's length
once, at reset, off the audio path.

`backing_size()` is a member of the configuration and not of the type, since what it counts comes
from the design (M2): a delay's is its longest time plus the read's reach, times its channels
(section 4.2).

### 3.2 The chain's reset

A chain that holds a stage with a backing has a reset that takes each, named by the stage it
belongs to, by its type or its name, in any order:

```cpp
CATENAE_CONSTINIT static float s_line[2 * 96'003]; // stereo, 2 s at 48 kHz and the read's reach
slap_chain.reset(memory.state, catenae::backing<slapback>(s_line));
```

`memory_of<Chain>`'s form takes them too, `reset(memory, backing<...>(...)...)`.
`backing<Stage>(values)` takes any container a span views, as `control` and `key` do, and its
values are writable. A chain with no backing keeps `reset(state&)`; a chain with one is reset
only with them, so a backing cannot be forgotten. The refusals follow the control's eight and the
key's, each printing alone in a backing's words: one missing, one extra, one given twice, one
naming a stage without a backing, one of another value type, one given as a bare span with no
stage, one naming a stage the chain has two of, a const container or a temporary one, and a value
that no span views (a `float` or a pointer). A temporary container is refused because the state
would view it after it is freed; a `catenae::span` given by value is a view of the caller's values
and is taken. A C++20 `std::span` given as a temporary is refused with the temporaries, a Limit of
the first version.

The prototype's refusals are 24 programs (`refusals.sh`): the chain's, the traits', the eight
holders' and the trusted reset's. On GCC 13 each fails with one error, the assertion that names
its mistake; the 24 print 20 messages, four pairs sharing one (a const container and a temporary;
a stage with `reset(state&)` and one with `rests_at_zero`; a value and a pointer; a backing
missing at the chain's reset and at the trusted one). Clang 18 prints the same 20 messages, and
after a stage that is itself written wrongly, or `oversample`'s refusal, one or two errors more,
the library's existing cascade over a type that is not a stage.

The variadic reset is visible to detection: a holder that asks whether `reset(state&)` can be
called is told yes, and the call fails at its assertion. What holds stages therefore dispatches on
`stage_traits<T>::has_backing`, never on detection. Each holder has a trusted reset,
`reset_backings(state&, backings...)`, which every member reaches through its holder; it asserts
that every stage with a backing in its list is given one, so a trusted reset that binds nothing
does not compile (the audit's finding 25).

### 3.3 Its length, and the checks

A backing's length is in no type, so the chain's reset checks it at the boundary: at least
`backing_size()` values, or the handler with `check::backing_length`, code 12. A longer backing is
taken, its first `backing_size()` values used. `backing_size()` is computed in `std::size_t`,
32 bits on the Cortex-M keys: where `(longest + reach)·Ch` would pass `SIZE_MAX`, the stage
returns `SIZE_MAX`, which no backing reaches, so the same check refuses it (`wrap_check` on the
M33: stereo at a longest of 2^31 frames, and 8 channels at 536,870,909, each `backing_size()`
4294967295, the chain's check over 6 values refusing). Such a longest is 12.43 hours of stereo at
48 kHz and is no real delay, but a time computed wrongly, a negative number converted to
`std::uint32_t`, can be one.

At the audit level the chain does three things more (M18):

- its state records the `backing_size()` each stage with a backing was bound with, in the order
  of `backings`, and every call (`process` in each form, and `flush`) compares the stages'
  designs' sizes with it, calling the handler with `check::backing_changed`, code 73, where one
  differs (`audit_check`: a longer longest, a smaller one, the second of two inside `steady`,
  and a smaller one before a flush, each code 73; a new time at the same longest passes);
- the reset checks that no two backings of one chain overlap, and that none overlaps the state;
- the entries check that no backing overlaps the call's `in` or `out`.

These are run-time checks where a caller's memory enters, and at the audit level on the
library's own promises, which D27 allows. The record is in the chain's state only at the audit
level, so the boundary level's state is the size it was. The prototype builds the record and
code 73; the two overlap checks are not prototyped (section 12).

### 3.4 A state that views its backing

A state with a backing is still trivially copyable, standard-layout and free of constructors
(D49), and all-zero storage is still "not yet reset": its view is null, and the audit level's
`ready` word catches a call before reset as it does today, every trusted reset binding what it
resets (section 3.2). What changes is what a copy means. A copy of a state that views a backing
is a second view of one line; running both corrupts both. So the card says it: a state with a
backing is not copied to make a second instance; a second instance is a second state reset with a
second backing. No check can see a copy (D49 keeps states trivially copyable), so it is an
assumption of use. Two more go with it, as AOU-013 states a plan's:

- a backing lives, and is used by nothing else, from the reset that binds it until the state is
  reset again or is no longer run;
- a backing is not a call's `in` or `out`, which the audit level checks (section 3.3) and the
  boundary level does not.

Each is numbered when it lands. The generic harness does not copy states: each check makes new
drivers, and each driver now allocates a backing for its state from `backing_sizes()` (section
6.1).

D42's fan-out still works: one mono configuration over as many states as there are channels, each
reset with its own backing.

### 3.5 A design set later

The configuration is shared by every state it serves (D34), and `set_design` cannot fail. So a
design set between calls cannot ask any state for more backing than it was bound with. By M17 a
state's longest is fixed while it is bound: a design whose `longest_frames` differs from the one
its state was bound with is the caller's broken precondition, and the chain's audit check refuses
it on the next call (M18). At the boundary level the stage, which reads its own state's length,
clamps each read's time to what is bound, so no read leaves the line; but the latency and the
tails it reports are the design's, and hold only while the longest is the one bound. Bound at
1000 frames and given a design of 2000, the latency reads 2000 frames while the impulse leaves
1000 late (the audit's `lead_stage clamp`); given a smaller longest, the tail is short. Both are a
Limit of the boundary level on the card. A longer or shorter line is a reset with a backing of
its size.

### 3.6 Holders

`named` and `steady` carry a backing to the stage inside them, as they carry a control. `parallel`
carries its arms' backings (section 9, D2). `planar_section` and `oversample` refuse it, each with
its own message (M12): `planar_section` because one `backing<Stage>` cannot bind the `Ch` states
of the mono chain it runs, `oversample` because it is a chain of three stages and would otherwise
inherit a chain's carrying. `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a
generator refuse it too, each in a backing's words beside its refusal of a control and a key
(M21); `refusals.sh` prints each of the eight.

A holder publishes its members' backings as a list, as it publishes their controls, and
`backing_sizes()`, a `std::array<std::size_t, N>` of each member's `backing_size()` in the order
of that list (M22), so a caller sizes every backing from the chain alone
(`chain_check sizes`: 2006 and 672 values, through a name and through `steady`). Its trusted
reset takes every backing of its chain's call, each member taking the ones that name its stages;
the chain's own reset checks the call and then calls it. `named` carries its stage's by
inheritance, a stage or a chain. In the prototype, the delay gives the same bits bare as inside a
chain, by its type or a name, inside `steady`, on an arm of `parallel` and in a named chain
inside a chain (`chain_check`). Two things it found: `oversample` needs its refusal written,
as above; and `chain(inner)` flattens a chain into its stages, so a chain inside a chain is a
stage of its own only under a name or a chunk of its own.

A name on a holder does not name the backings inside it: `backing<A>` over
`name<A>(steady<H>)` is refused as naming no stage, and a chain of two named holders of one stage
type is told to give each a name. Controls behave the same way, so the rule is one; the
message's advice, which names the stage and not the holder, is reworded in the first pull request
to say that a backing names the stage, by its own name. Replaced for a backing on 2026-12-25 by
`docs/design/steady.md` 4.4: a holder's name binds the backing inside it, where there is one. A
control is still named by its stage, so the rule is no longer one for both; what a control does
under a holder's name is an item of its own (that note's Q2).

A holder written outside the library cannot yet carry a backing: it would need
`detail::reset_member` and `detail::concat_backings`, which `scripts/check_detail.py` keeps out
of a reader's code. The same is true of a holder of controls today. A public form of both is a
later change (section 12).

A dry and wet pair is not one `parallel`: `parallel` runs its arms on two groups of one port's
channels. A pair duplicates the channels ahead of it (`mix`, 2 to 4), runs the dry pair on one
arm and the delay on the other (`parallel<A, B, align::by_caller>`, since a `delay_line` has no
exact latency, D43), and sums after it (`mix`, 4 to 2). The example says how (section 6.3).

### 3.7 The C ABI

A manifest row whose chain holds a backing is a kind of its own, and its `init` is its own, since
the generic `chain_init` resets with no backing and meets the chain's assertion. Its `init`
takes, after the state, each backing's pointer and count in the order the row lists them, and
returns `CATENAE_C_BACKING_LENGTH` (12, after the key's 11, `CATENAE_C_KEY_LENGTH`) for one that is
short, and a status of its own for a null pointer with a count above 0; a pointer not aligned for
`backing_value` is the caller's broken precondition, an assumption of use. The row exports
`catenae_c_<name>_backing_sizes(configuration, configuration_size, sizes, count)`, which writes
the chain's `backing_sizes()`, in the manner of the table designs' `_<maker>_layout`, which gives
a size known only at run time. This rewords D45, whose sizes are constants (section 7). A buffer
handed in from Python is held by the bridge's object for as long as the state it backs, so it is
not freed while the state views it.

## 4. `delay_line`

### 4.1 Its type

```cpp
template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite>
class delay_line;   // S: float or double first (M5); Read: truncated, linear or hermite (M6)
```

Ports `port<S, Ch>` in and out, 1:1, in place, input group 1. Configured by a
`delay_line_design<S, Read>`, whose weights number 1, 2 or 4 by `Read`, made by `from_spec()`
from a `delay_line_spec<S>`; the stage has its own `from_spec()`, which returns the stage or the
designer's status (CAT-STAGE-017), and the spec its `with_` setters (CAT-STAGE-015):

| Member | What it is |
|---|---|
| `frames` | the whole frames of the time, a `std::uint32_t` |
| `fraction` | the time's fraction of a frame, in `S`, on [0, 1); 0 for a truncated read |
| `longest_frames` | the longest whole time this design's states are bound for (M2, M17) |
| `fade_frames` | how long a crossfade to a new time lasts; 0 jumps at the next call |

The spec is in frames because the glossary's rule is that a time is counted in frames, and in
the stage's own type, not `double`, as D58's `svf` spec is, so a `float` image that designs a
delay at run time links no software double (D36's gate). A spec may be in the caller's units
(`ppm_spec`'s milliseconds, `async_servo_spec`'s seconds); this one is not, since a frame count is
what the backing is sized by, and a host that holds milliseconds turns them into frames at its
rate, one multiply, the host's. `from_spec` refuses, each with its status:

- a time past `longest_frames`;
- a fraction outside [0, 1) or not a number, and a fraction other than 0 for a truncated read;
- a time below the read's least (section 4.3);
- a `longest_frames` past 2^32 - 1 less the read's reach.

The size that wraps in `std::size_t` is the stage's to refuse, since the designer does not know
`Ch` (section 3.3).

### 4.2 Its line

The state holds the view of its backing, the length it was bound with, the frame it writes next,
and its reads (section 4.4). The line is circular, frame-interleaved, `Ch` values a frame, and
holds `longest_frames` plus the read's reach: 1 frame for a truncated read, 2 for a linear and 3
for Hermite's, since each frame is written before it is read, so a time of 0 reads the frame just
written. `backing_size()` is that many frames times `Ch`. Two seconds of stereo at 48 kHz with
Hermite's read is 2 x 96,003 values, 768,024 bytes in `float`, sized when the rate is known
rather than for the highest rate the type allows; the trial's line is `MaxFrames + 4` frames a
channel.

### 4.3 Its reads

A read at a time of `d` whole frames and a fraction `f` is the input `d + f` frames ago:

- truncated: `x[n - d]`, a copy, bit for bit in every format; the least time 0;
- linear: `(1 - f) x[n - d] + f x[n - d - 1]`; the least time 0;
- Hermite: Keys' cubic convolution at a = -1/2 over `x[n - d + 1]` to `x[n - d - 2]`, its weights,
  oldest frame first, `-f²/2 + f³/2`, `f/2 + 2f² - 3f³/2`, `1 - 5f²/2 + 3f³/2` and
  `-f/2 + f² - f³/2`; the least time 1 frame, since its first point is one frame later than the
  time it reads.

Since a change of time is a crossfade (M7) and never a moving read point, a read's fraction is
fixed for as long as the read lives, so its interpolator is a fixed filter: the designer computes
its two or four weights once, from `f`, and a frame's read is two or four multiplies and adds per
channel (section 9, D1). The weights' form costs less than the Horner form TapTools evaluates each
frame on every key, the stage's own read in either form (section 4.7), and is the more accurate:
over 10^6 random fractions and points in [-1, 1) in `float`, its largest error against the read
in `long double` is 4.264e-07 (rms 4.20e-08) and the Horner form's 8.630e-07 (rms 5.30e-08), the
two differing by at most 1.013e-06 over those draws, which is not a bound (`measure weights`).

A truncated read is the fixed `delay` bit for bit (`host_check`, compared over 5,800 frames at a
time of 100, and the same checksum on every key). Hermite at a fraction of 0 is the truncated read
bit for bit for finite input other than -0 (M23): its sum starts from `S(0)`, so -0 in gives +0
out, and an infinity makes not a number through `0·inf` in the three frames whose other weights
are 0 (the audit's finding 16). `host_check` pins the claim on finite noise.

### 4.4 Its crossfade

The state holds up to three reads, each its whole frames and its weights:

- **At rest**, one read, `A`, whose time is the design's.
- **A crossfade**: at the top of a call, and on the frame a running fade ends, the stage compares
  its design's time with the time it holds last; where they differ it starts a read `B` at the
  new time and crossfades from `A` to `B` over the design's `fade_frames`. Frame `k` of a fade of
  `L` frames writes `a + g·(b - a)`, `a` and `b` the two reads, with `g = k·(1/L)` computed from
  the frame's count and not accumulated, as `ramped_biquad`'s rows are, `1/L` the design's; the
  last frame writes `b` exactly (M11, M24). So a constant passes a crossfade unchanged (`host_check`:
  a truncated read of a constant through 600 calls, a design every 7 calls and fades of 1001
  frames, 0 values off; the form `(1 - g)·a + g·b` moves 1344 of them by its rounding). Then `B` is
  the rest. Above 2^24 frames `float(k)` is a staircase, so a fade that long reaches its last
  frame's `b` from a gain that stepped; the card says so.
- **A design set while it runs** (M10): the running blend, `a + h·(b - a)` with `h` held where it
  stands, is one side, and a third read `C` is faded in against it at once over the new design's
  `fade_frames`, by the same form. When it ends, `C` is the rest and `A` and `B` are dropped.
- **A design set while three reads run** waits, and is taken up on the frame the third read's fade
  ends, so a stage never holds more than three reads (M15). Taken on its frame, the output does
  not depend on how the caller splits its calls or on a chain's chunk (`host_check`: calls of 37
  frames against calls of 0 to 80, fades spanning calls and a fourth design waiting, the same
  bits for each read). A fade of 2^32 - 1 frames holds a waiting design for about a day at
  48 kHz.
- **A design whose time is the one already fading in** starts nothing: the running fade goes on
  at its own length (section 9, D6).

A fade of 0 frames is a jump at the next call, a click on a live signal, which the card says.

### 4.5 Latency, tail and residue

Its latency is the design's time, `frames + fraction`, nominal, with a deviation the designer
reports (M25): the largest departure of the read's group delay from the nominal at nine stated
points, 0 to 1/2 of Nyquist in sixteenths of π, in the design's type. At a fraction of 0.37 it is
0.1135 frames, and 0.0878, 0.1500, 0.1500 and 0.0878 at 0.1, 0.25, 0.75 and 0.9, and 0 at 0 and
0.5, the same for linear and Hermite, whose phase agrees at every frequency sampled; up to 0.9 of
Nyquist the departure is larger, 0.2165, 0.6816 and 1.3078 frames at fractions of 0.1, 0.25 and
0.37, which the card states (`measure deviation`: the designer's points against a grid of 4096 in
`long double`, equal at every fraction to the printed figures). A truncated read's deviation is 0.
The latency is not a constant of its type, so `has_exact_latency` is false and `parallel` aligns
it by hand (D43). While a crossfade runs the output is two or three times at once and has no
single latency, a Limit on the card.

Its tail is the design's `longest_frames` plus the read's reach, which covers every read the
state can hold while the longest is the one bound (M17), and its practical tail is the same (M19):
a configuration cannot see the fades its state runs, nor a design that waits, so only the exact
tail covers them. A flush writes it: 1003 frames for a longest of 1000 and Hermite's 3, the
impulse's four weighted frames the only ones not zero (`chain_check flush`). A caller who knows
its delay is at rest flushes fewer. A delay adds nothing to a silence, so its residue is 0.

### 4.6 The limits its card states

- A crossfade between two times of one signal is a comb filter while it lasts, its notches set by
  the two times' difference. At its middle the linear law leaves two uncorrelated reads 3.01 dB
  down: the expectation over the middle 256 frames of a fade of 4096 is -3.005 dB, and on noise
  they measure -2.99 dB. Two reads in opposite phase leave `|1 - 2g|` of a tone: over the middle
  128 frames of that fade the law's largest is 3.125e-02 and the stage's output on a tone whose
  two reads are half its period apart is at most 1.096e-02 (`measure fade`).
- A fade of 0 frames clicks; a fade past 2^24 frames steps its gain (section 4.4).
- An interpolated read is a low-pass at most fractions. At a fraction of 0.5, linear's response is
  -0.108, -0.688, -3.010, -8.343 and -16.113 dB at 0.1, 0.25, 0.5, 0.75 and 0.9 of Nyquist, and
  Hermite's -0.002, -0.074, -1.072, -5.256 and -12.663 dB, each from its weights and the same,
  within 0.001 dB, measured on the stage (`measure response`).
- Hermite's read overshoots: the sum of its weights' magnitudes reaches 5/4 at a fraction of 1/2,
  and -1, 1, 1, -1 reads 1.25 (`measure overshoot`). A `float` delay ahead of a `convert` to a
  fixed-point format can clip there.
- A value that is not finite spoils the frames that read it: one frame for a truncated read, two
  for linear and four for Hermite at rest; twice that in two reads; and three times in three, the
  held blend reading its second read even at a held gain of 0 (`measure nan`: 1, 2 and 3; 2, 4
  and 6; 4, 8 and 12).
- Hermite at a fraction of 0 equals the truncated read for finite input other than -0 (M23).
- Its latency's deviation is stated to half of Nyquist and is larger above it (M25).
- At the boundary level, a design whose longest differs from the one bound leaves the latency and
  the tails the design's and not the line's (M17).
- A copy of its state is not a second delay (section 3.4).
- It has no feedback: its output is its input, late, and an echo that repeats cannot be built
  from it, a chain having no cycles (M9).

### 4.7 What it costs

Instructions a frame (packets on Hexagon), the mean over 200 calls of 64 frames, stereo `float`
unless it says mono, a time of 4800 frames and 0.37 (`table.py`, 1 and 2), counted again after
M24's form:

| | M4 | M4F | M33 | M55 | Hexagon |
|---|---|---|---|---|---|
| the library's `delay<float, 2, 4800>` | 21.2 | 18.2 | 19.2 | 15.2 | 4.1 |
| truncated, at rest | 22.9 | 31.8 | 31.7 | 28.3 | 9.7 |
| linear, at rest | 293.6 | 49.9 | 49.9 | 55.2 | 18.6 |
| Hermite, at rest | 584.7 | 70.8 | 70.7 | 72.6 | 25.7 |
| Hermite, at rest, the Horner form | 1452.3 | 92.2 | 92.2 | 93.2 | 35.8 |
| Hermite, at rest, mono | 295.1 | 37.9 | 37.9 | 38.9 | 16.7 |
| the trial's `delay_line`, Hermite | 2852.3 | 323.2 | 264.8 | 266.8 | 452.2 |
| truncated, two reads | 337.0 | 50.1 | 50.1 | 53.1 | 21.5 |
| truncated, three reads | 581.0 | 69.0 | 68.0 | 74.0 | 29.2 |
| linear, two reads | 890.4 | 97.9 | 96.9 | 100.9 | 36.8 |
| linear, three reads | 1407.3 | 152.0 | 151.9 | 156.9 | 52.9 |
| Hermite, two reads | 1512.3 | 146.0 | 146.0 | 148.1 | 57.0 |
| Hermite, three reads | 2285.9 | 211.0 | 211.0 | 217.1 | 106.1 |
| Hermite, three reads, mono | 1157.5 | 92.2 | 91.2 | 96.3 | 46.0 |

The M4 is the M4 with no FPU, whose `float` is software.

- **A truncated read** costs 1.7 times the fixed delay on the M4F, 1.9 on the M55 and 2.4 on
  Hexagon. With the stage's line made a constant length the Arm keys do not move (the audit's
  finding 37), so the likelier cause is its two indices, each with its own wrap, where the fixed
  `delay` reads and writes one slot.
- **Hermite at rest** is 3.9 times the fixed delay on the M4F. The stage's own read in the Horner
  form costs 1.30 times the weights' form there, 1.39 times on Hexagon and 2.48 times on the M4
  with no FPU (D1).
- **A third read** costs over two: for Hermite 1.45 times on the M4F, 1.51 on the M4 and 1.86 on
  Hexagon; for linear 1.55 on the M4F and 1.44 on Hexagon. The worst call of Hermite's three reads
  is 212.1 instructions a frame on the M4F against 147.0 for two (`table.py`, 3).
- **The trial's delay** costs 4.6 times the sketch's Hermite at rest on the M4F and 17.6 times on
  Hexagon, for causes that differ by key. Each frame of each channel it takes a `floor` of the
  read's position, wraps four indices by two integer remainders each, evaluates the Horner form,
  runs the loop's DC blocker though the feedback is 0, ticks three ramps and converts its time
  from milliseconds to frames. On the M4F the audit's variants put 41.6 instructions a frame on
  the `floor`, 33.2 on the remainders, 78.7 on the DC blocker and flush, 18.4 on the ramps and 20
  on the mix's branch. On Hexagon most of it is the mix's branch: Clang hoists `cosf` and `sinf` of
  the mix's angle out of the channel loop and calls them every frame, though at a mix of 100 the
  source returns before them, and the sysroot's musl `floorf`, `cosf`, `sinf` and `memset` are
  compiled without optimization; with the branch removed alone the trial costs 212.1 packets, and
  with the remainders replaced by compares 450.1 (the audit's finding 10, its objdump the lead's).
- **The reset** of a stereo backing of 2 s at 48 kHz, 192,006 values, is 240,137 instructions on
  the M4F and 600,171 packets on Hexagon, 1.25 and 3.13 a value (`table.py`, 4), once and off the
  audio path. Both compilers already make the stage's loop one `memset`; Hexagon's 3.13 is the
  sysroot's `memset`, compiled without optimization.

## 5. Fixed point

A later part (M5), its design this section's, its choices M26 to M29. D47 puts fixed point in a
stage's first version where the stage is a copy, as `delay` is, and a truncated `delay_line` at rest
is a copy; but its crossfade multiplies, and a linear or Hermite read is a filter, so the stage as a
whole is new numeric design and D47's later clause holds. The numbers below are the model's,
`docs/sketches/delay_line_fixed/model.py` (`python3 docs/sketches/delay_line_fixed/model.py` for the
choices it weighed, with `chosen` for the design as chosen), in exact integers against `double` at
the same fraction, over 64 fractions drawn at random and 4096 frames of noise each.

### 5.1 The fraction and the weights

In q15, q31 and Q4.27 a spec's `fraction` is a `std::uint32_t`, `q`, counting 2^-32 frames (M26),
and a truncated read's must be 0. The designer works in 64-bit integers: `f = q`, `f2` and `f3` its
square and cube in Q0.32, each rounded half up from the product before it, and each weight's double
in units of 2^-32 from Keys' polynomials (section 4.3), rounded once half up to Q1.30 (a shift of 3);
the largest in magnitude takes what the four lack of 2^30, so they sum to exactly 1.0 (M27). A
linear read's weights are `(q + 2) >> 2` and 2^30 less it. The design is the same bits on every
target and links no `float`; a design made in `float` instead was measured 38 dB worse in q31
(-149.8 against -187.7 dB rms) and 24 dB worse in Q4.27. The deviation (M25) is computed in integers too, at
the same points from the Q1.30 weights and tables of the cosine and sine in Q1.30, its quotient in
Q28, and is stated in 2^-32 frames, within 2^-24 frames of `double`'s at the same fraction.

### 5.2 The reads

Every fixed format's weights are Q1.30 (M28). A read's products are summed exactly in an `int64`:
q15's as Q45, q31's as Q61 and Q4.27's as Q57, Hermite's weights summing to at most 1.25 in
magnitude, so four products stay under 2^63. The sum is rounded once, half up, by 30 bits, and
saturated to the word. A constant passes a read unchanged, its weights summing to 1.0 exactly, and a
truncated read is the fixed `delay` bit for bit. At rest, noise to -1 dBFS (1.0 in Q4.27):

| Format | Read | Largest error | rms, dB re 1.0 |
|---|---|--:|--:|
| q15 | linear, Hermite | 0.500 LSB | -101.1 |
| q31 | linear | 2.224 LSB | -191.9 |
| q31 | Hermite | 5.335 LSB | -187.7 |
| Q4.27 | linear | 0.605 LSB | -173.3 |
| Q4.27 | Hermite | 0.807 LSB | -173.2 |

A word's own rounding, 1/sqrt(12) of its last bit, is -101.1 dB in q15, -197.4 in q31 and -173.4
in Q4.27, so q15 and Q4.27 reach it. q31's floor is its weights': Hermite's four are up to 3.9963 of
Q1.30's last bits from Keys' values, summed (`docs/sketches/delay_line_fixed/every_fraction.cpp`, over all 2^32
fractions), and at -6 dBFS the error falls to 3.277 LSB and -191.8 dB. Hermite overshoots by up to 5/4
(section 4.6): in q15 and q31, 103 of the 262,144 frames at -1 dBFS pass the rail and are saturated
there; Q4.27 has the headroom.
`sample_traits`' Q1.14 for q15, as this section first said, gave 3.887 LSB and -92.4 dB with
Hermite (M28).

### 5.3 The fade

The fade's gain is Q0.32, `g = floor(k 2^32 / L)` at frame `k` of `L`, carried from frame to frame
by its quotient and remainder, an add and a compare, and exactly `b` on the last frame as in `float`
(M24). `k floor(2^32 / L)` instead drifts by up to `k` units: 10,853 LSB of q31 at `L` of 48,000.
The fade works on the reads' sums (M29): `a + floor(g (b - a) / 2^32)`, the product split at 32
bits so that it stays in 64, then the one rounding and saturation of section 5.2; three reads hold
the blend's sum the same way. Rounding each read first instead clips a Hermite read that passes the
rail before the fade: 1,059 LSB of q15 (-70.5 dB rms) at -1 dBFS. Faded once, Hermite to the
truncated read at -1 dBFS:

| Format | `L` | Largest error over `k` = 1, `L`/3, `L`/2, `L` - 1 | rms, dB re 1.0 |
|---|--:|--:|--:|
| q15 | 1000, 48000 | 0.500 LSB | -101.0 to -102.8 |
| q31 | 1000, 48000 | 4.431 LSB | -188.5 to -196.7 |
| Q4.27 | 1000, 48000 | 0.670 LSB | -173.2 to -173.3 |

### 5.4 What it keeps

The state's gain and its remainder replace `float`'s reciprocal, the design holds the quotient and
remainder of 2^32 by `fade_frames`, and q31 and Q4.27 are one kernel, their words the same. A fade
longer than 2^32 - 1 frames is the spec's limit already. Its floors are pinned by the battery
against `double` as Limits, and its bits by a model in the battery written again from the
requirements. The tables above are of noise, whose signs seldom follow the weights'
errors: the bounds for any input, at rest and in a fade, are CAT-DELAY-LINE-027's.

## 6. The harness, the C ABI and the pages

### 6.1 The battery

The generic harness's driver takes a stage or a holder with a backing: it allocates one backing
for each entry of `backing_sizes()`, fills it as it fills the state, and resets through the
holder's trusted reset, or the stage's own; its copy stays deleted. So every check that makes a
driver (`reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`,
`splitting_is_bit_exact` and the rest) runs on a stage with a backing and on a chain, `steady` or
`parallel` holding one (`harness_check`: each read, mono and stereo, a line that every call wraps,
the longest time, and four holders). A fixture stage with a backing, and a broken fixture for each
check it meets, go in `tests/fixtures/`. The delay's own battery:

- every read against its definition in long double, and a model with no ring;
- a truncated read bit for bit against the fixed `delay`;
- the crossfade's gains on every frame, in M24's form, and a constant through a crossfade;
- a design set mid-fade and mid-third-fade, under any split and any chunk (M15);
- the refusal of a size that wraps, on a 32-bit leg;
- the backing's checks, each through the trap, and the audit level's record (code 73);
- the card's limits.

### 6.2 The ratchet, the probes and the link gate

Rows for each read at rest and in a crossfade, in `float`, at 2 channels, and the designer's
`callmax`; a probe set with `link_gate.DelayLineImageHasNoSoftwareDouble`, its designs made at run
time in `float`.

### 6.3 The C ABI, the example, the notebook and the guide's page

The example is TapTools' case: a slapback whose time a host sets in milliseconds at a rate it
learns at run time, its backing sized for two seconds at that rate from `backing_sizes()`, in a dry
and wet pair: a `mix` duplicating the channels, `parallel` by the caller with the dry pair on one
arm and the delay on the other, and a `mix` summing them (section 3.6). The C ABI gains its section
and the new kind of row (section 3.7), the notebook measures the reads' responses and the
crossfade's comb, and the guide's page, written by a Fable agent (D53), says where the line is and
who owns it.

## 7. What this decision rewords

Rows of `PLAN.md` section 1:

- **D10**: three exceptions are stated as such, the third that a stage with no `backing_value`
  takes no backing.
- **D27**: a reset that takes a backing checks its length at the boundary; at the audit level the
  chain records each backing's size and checks it on every call, and checks the backings' overlap
  with each other, the state and a call's buffers.
- **D34** and **D49**: a state may view storage the caller supplies; such a stage resets with it,
  and has neither `reset(state&)` nor `rests_at_zero`, so "exactly one of the two" becomes "one of
  the two, or a reset that takes its backing".
- **D37**: storage the caller supplies serves a state as well as a table design, and "a design
  that fixes a size (a tap count) is a type" gains "unless what it sizes is a backing the caller
  supplies".
- **D42**: the fan-out's states each take their own backing.
- **D43**: "a delay whose length is set at run time" is this; `parallel` carries a backing.
- **D45**: the C ABI's init takes each backing, and its sizes are an exported function as a
  table design's layout is.
- **D50**: a chain with a backing has a reset that takes it, and none without; `memory_of` holds a
  single instance's state and workspace, its backings the caller's.

And elsewhere:

- **`PLAN.md` 3.2**: the `state` row ("everything one instance remembers") gains the backing it
  views, and the `reset` row the reset that takes one.
- **`PLAN.md` 3.4**: the boundary list gains the reset's length check.
- **`PLAN.md` section 4**: the chain's reset gains its form with backings.
- **`PLAN.md` 7.5**: the C ABI's storage, `init`'s arguments, and its count of kinds of row.
- **`PLAN.md` 9.7**: the table's fourth row gains the state's case beside the FFT plan's, and the
  cost paragraph the reset's cost of a backing.
- **`PLAN.md` section 13**: the run-time delay leaves the list; the delay's time at signal rate
  stays, now the echo's (M20).
- **The glossary**: a row for *backing*, telling its sense apart from `with.h`'s "the setter it
  backs" and from a back end; and the `state`, `reset` and `holder` rows.
- **`docs/contracts/stage.md`, `chain.md` and `c_abi.md`**: each the section its row above changes.
- **`docs/assumptions.md`**: the three assumptions of section 3.4.
- **`CLAUDE.md`**: CG's paragraph, where T5 stands open.
- **`trial/README.md`**: T5 decided.

## 8. Questions for the maintainer

None is open. The four the draft put to the maintainer are M13 to M16, and the audit's nine are
M17 to M25.

## 9. What the draft decides that no answer covers

- **D1.** A read's interpolator is a fixed filter whose weights the designer computes once.
- **D2.** `parallel` carries its arms' backings, so a delay set at run time can sit in an arm.
- **D3.** The spec is in frames and in the stage's type, a fraction in `S` beside whole frames, so
  a `float` designer links no software double.
- **D4.** The line is written before it is read, so a truncated or linear read's least time is 0
  frames and Hermite's 1.
- **D5.** `backing_size()` saturates at `SIZE_MAX` where its product would wrap, so the boundary's
  length check refuses it (section 3.3). (The draft's D5, that a design's longest is fixed while its
  states live, is M17.)
- **D6.** A design set while a fade runs, whose time is the one fading in, starts nothing: the
  running fade keeps its own length, and a new fade length takes effect at the next change of time.
- **D7.** What holds stages dispatches on `has_backing`, never on detecting `reset(state&)`
  (section 3.2).

## 10. Pull requests

1. **The contract.** `backing_value`, `backing_size()` and the reset that takes one in the stage
   traits, with `backings`, `has_backing` and `owns_backing`; `backing<Stage>(values)` and the
   chain's reset with its refusals; `check::backing_length` at the boundary, and at the audit
   level the chain's record (`check::backing_changed`) and the overlap checks; `named`, `steady`
   and `parallel` carrying it with `backing_sizes()`, and the others refusing; the harness's
   driver; fixtures, compile-fail cases, requirements and the contract pages' sections.
2. **`delay_line` in `float` and `double`.** The stage and its designer, its battery in an image of
   its own, its requirements, the ratchet's rows and the probe.
3. **The pages.** The example, the C ABI's section and its new kind of row, the notebook and the
   guide's page.
4. **Fixed point.** q15, q31 and Q4.27, by section 5's design (M26 to M29).

## 11. What would stop the work

- If a state that views its backing cannot keep D49's form (trivially copyable, all zero not yet
  reset) under some holder, the work stops and reports it.
- If the three-read fade costs more than the maintainer will accept beside the two-read one, the
  counts go to the maintainer before the stage is written. They are section 4.7's, which differ by
  key: Hermite's three reads 211.0 instructions a stereo frame on the M4F against 146.0 for two
  and 70.8 at rest, and 106.1 packets on Hexagon against 57.0.
- If `parallel` cannot carry a backing without changing its latency contract, D2 goes back to the
  maintainer. The prototype carries one with no change to it (section 3.6).
- If US 5,781,461 is found in force, the crossfade goes back to the maintainer before the stage is
  written.

## 12. What this design has not done

- The echo (M9): feedback through a DC blocker, a wet and dry mix inside the stage, and a time that
  scrubs as a tape loop does, with the delay's time at signal rate and the unit of time it needs
  (M20).
- A `parallel` that aligns at run time, a look-ahead limiter or a reverb over a backing (M3).
- A holder written outside the library, which needs a public form of the trusted reset for
  backings and for controls alike (section 3.6).
- Fixed point (M5), and `multitap`.
- The audit level's overlap checks (section 3.3) and the C ABI's kind of row are not prototyped;
  the audit level's record and code 73 are.
- MSVC and AppleClang have not compiled the patch.
