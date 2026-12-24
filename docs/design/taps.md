<!-- Copyright 2026 Timothy Place -->

# Several reads of one line: the line made public, and a multitap: its design

**Status: revised on 2026-12-18 by the audit of that day (`docs/audits/2026-12-18-taps-design.md`,
46 findings, 8 of them major) and by the nine choices of its record the maintainer made, each as
recommended (H9 to H17). `docs/audits/2026-12-18-taps-design-response.md` says what was done for
each finding. Section 9's sixteen items the maintainer kept as written on 2026-12-19 (H18), and
decided the design the same day: it is a decision of its own, *Several reads of one line*, numbered
when it lands (D71 being the cancellers'), its work the milestone CH. Nothing in the library has
changed for it.** This is the design that answers issue 130, *Several reads of one line on a
backing: a multitap, or delay_line's read made public*. D67 gave a line on a backing and
`delay_line`, which reads it at one time; D68 gave `feedback_delay`, which reads it at one moving
point. An effect that reads one line at several points, or at a point of its own making, has
neither: the read over a backing, the frames it takes and its least time are private, and written
twice. `docs/design/caller_storage.md` section 12 left "`multitap`" among what it had not done.

Section 1 is what the maintainer settled on 2026-12-18 and 2026-12-19, H1 to H18. Sections 2 to 7
are the design, each choice the maintainer made marked with its row, as (H2). Section 8 is the four
questions the first draft asked, with their answers; section 9 what this revision decides that no
answer covers, which the maintainer kept as written (H18); and sections 10 to 12 the pull requests,
what would stop the work, and what this design has not done. Where this document and `PLAN.md`
disagree, `PLAN.md` is right.

It is written over `9f0203a`, the head of pull request 146, the feedback delay in fixed point, which
was open then and merged on 2026-12-19. Its numbers come from a throwaway sketch,
`docs/sketches/taps/`, whose `README.md` gives every command in full: a patch that makes the line
public and moves both stages onto it (`line.patch`), the library's own batteries, ratchet rows,
probes and link gate run over it, and a multitap over the line, counted in the ratchet's build on
the M4 with and without its FPU, the M33, the M55 and Hexagon. A number below names the program that
prints it: `measure` with its section, `table.py`, `line_table.py`. A number that is the audit's and
that no program of the sketch prints is quoted as the audit's, with its finding. The sketch as it
was audited is kept in `docs/sketches/taps/as_audited/`.

## 1. What was settled on 2026-12-18

H1 to H4 were answered before anything was written, and H5 to H8 on reading what the first sketch
found. H4 is the maintainer's own over the recommendation.

| Row | What was settled |
|---|---|
| H1 | Both of the issue's two, the read first. The first part makes the read over a backing public and moves `delay_line` and `feedback_delay` onto it with no bit moving. The second is a multitap, a stage of catenae's, built on it. |
| H2 | The public read is a small line type: a trivially copyable aggregate a state embeds, holding the backing's pointer, its length and where it is written, with members that bind it, write a frame and read at a time. The wrap around the line's end and the frames a read takes are inside it. A freeze is not writing. |
| H3 | The multitap's count of taps is in its type, `multitap<S, Ch, Taps, Read>`, and its design holds the taps by value, refused at compile time past the 512 bytes a configuration may be. tap.multitap~'s 100 taps do not fit: CatTools caps its object, or writes its own stage over the public line. |
| H4 | A tap's change of time is a glide, as `feedback_delay`'s: the read point moves to the new time and the pitch of what it reads bends, its weights made every frame while it moves. *The maintainer's own choice over the recommendation, which was `delay_line`'s crossfade.* |
| H5 | A frame of the multitap's output is its taps as channels, `Taps x Ch` of them, and each tap's gain and pan are `mix`'s, after it. The multitap has no gain and no sum of taps of its own. |
| H6 | The line's type is `line<S, Ch>`, in `catenae/line.h`. |
| H7 | The multitap reports a latency of 0, and its card says each tap is late by its own time. |
| H8 | The work is a milestone of its own, CH, before C9: the line is public surface the freeze takes in. Its first pull request follows pull request 146's merge, and CN's pages go on beside it. |

H9 to H17 are the audit's nine choices, Q1 to Q9 in order, each answered as recommended.

| Row | What was settled |
|---|---|
| H9 | H5 stands after what the audit found of it. The multitap's card and page state that `mix` ramps coefficients and not a pan, with the dip and the host's remedy, the cost on each key in the ratchet's build, and the memory. A pan stage, an angle ramped for each input, is an issue of its own after CH. (Q1) |
| H10 | Each tap keeps the two words its glide started with, and its sigma in fixed point. A design's `glide_frames` reaches a tap only in the design that gives that tap a new time, and a `glide_frames` of 0 jumps the taps whose time is new and no other. A tap's state is 56 bytes in `float` and 96 in `double`, with a Hermite read. (Q2) |
| H11 | The library's fixed-point `feedback_delay` takes a running glide's speed to the new glide's scale where a design is taken up, in pull request 146, before it merges. *Done: `9f0203a`.* (Q3) |
| H12 | The read point's overflow in the library's `feedback_delay`, in `float` and `double`, is fixed in a pull request of its own after 146 merges and before CH's first: the step into the point saturates, the battery runs the case under the sanitizer, and the rows it moves are recorded again from its Bench run. *Pull request 152.* (Q4) |
| H13 | The multitap's designer refuses what `feedback_delay`'s refuses: a fraction at the longest time is `out_of_range`, a truncated read's fraction is accepted and dropped, `glide_frames` is at most 2^24, and the longest time is what the Q32.32 point holds, in every format, 2^31 - 1 less the read's `before`. Fixed point's 8,388,607 frames are Q23.8's, the control's, and are not carried. (Q5) |
| H14 | The line checks at the audit level only, with the fuller set of the audit's finding 12, and has no clamp in its read. It gives the author the bound to hold a time to, for a frame the author names, and the page shows the hold. (Q6) |
| H15 | The order of the multitap's loop is not contract. The stage chooses by its read: a truncated read frame by frame, a Hermite read tap by tap, a linear read by this revision's count in the ratchet's build on five keys, which is frame by frame (section 4.8). The line is `Chunk - 1` frames longer for every read. (Q7) |
| H16 | The line is the aggregate as designed, its three members public, inside C9's freeze, once the six points of the audit's finding 13 are settled. The frozen surface is listed in this design (section 3.8). (Q8) |
| H17 | A model of the fixed-point multitap, and the maintainer's reading of what it measures, come before the fixed-point pull request. (Q9) |

H18 is the maintainer's answer of 2026-12-19 on reading the revision.

| Row | What was settled |
|---|---|
| H18 | Section 9's sixteen items, what the revision decided that no answer covered, stand as written. With no question open, the design is decided. |

H19 to H25 are the maintainer's reading of the fixed-point model, of 2026-12-23 (H17; section 5.1
has what it measured), each answered as recommended.

| Row | What was settled |
|---|---|
| H19 | The library's fixed-point glide step leaves int64 for designs the designers accept, in `feedback_delay` itself. It is held in the shared `detail::glide_step_fixed`, for both stages, in a pull request of its own before the multitap's fixed point, as a fix to `feedback_delay` and as H12's was for `float` and `double`: with a requirement saying the point is held at its word's ends, and a test that runs such a chain. No bit of `feedback_delay` moves where its step was defined. |
| H20 | The step holds the read point, the error and the new speed: the point to its word, the error to int64, the speed to 2^61 as a design taken up holds it, so that no sum of the step can leave int64 at any glide length, with nothing to prove. The error's precondition, a goal that is not negative, is checked at the audit level. |
| H21 | With the error held, a point more than 2^31 frames under its goal is pulled as though 2^31 frames under, and returns later than `double`'s. That is a Limit beside the corner's, pinned by a test from the word's least; the error is not carried in 65 bits. |
| H22 | The fixed-point multitap has a probe set of its own, `multitap_fixed`, with its link gate, as `feedback_delay`'s fixed point has. |
| H23 | The corner of section 4.4 in fixed point, across widening sigmas, passes E27's 0.7 %: it is a Limit of the multitap's own, its measured rows pinned. |
| H24 | The multitap states no floor of its own for a tap at rest: it pins that such a tap is `delay_line`'s read bit for bit. `delay_line`'s own requirement, which the model's input passes, is looked at apart. |
| H25 | A gliding tap's distance from `double`'s is stated as a function of the jump: over glides of 1 to 48,000 frames, which the model measured by the jump, the larger of 2e-6 frames and half the jump times 2^-32. A longer glide adds a term the jump does not carry (6.594e-06 frames at a glide of 1,048,576 over a jump of 1,000), which the fourth part measures before it states the limit. With it the output's floor against the `double` read at the fixed tap's own point. |

H26 is the maintainer's answer of 2026-12-23 to a second finding of the same step, as recommended.

| Row | What was settled |
|---|---|
| H26 | A fixed-point glide can fail to end: from rest, a time 2^-20 frames or more away, to 1.42e-3 frames at the longest glide, gives a speed that rounds to 0 and stays 0, and the step gives back the state it was given on every later frame. It is mended in the shared `detail::glide_step_fixed`, in the hold's pull request: a speed of 0 that would stay 0 short of the time is made one unit toward it, so the point crawls there, 2^-32 frames a frame, and the glide ends. The step changes nowhere else; CAT-FEEDBACK-DELAY-027 says it, and tests pin where it acts and the frames such glides end on. |

## 2. Scope, sources, and what the work changes

### 2.1 Scope

In it:

- A public type for a line over a backing, with the read `delay_line` and `feedback_delay`
  share, the numbers of a read, the bounds a stage holds a time to, and the function that makes
  a read's weights (section 3).
- `delay_line` and `feedback_delay` written over that type, every output bit as it is.
- `multitap<S, Ch, Taps, Read>`: `Taps` reads of one line, each at a time of its design, each
  gliding to a new one (section 4); in `float` and `double` first, then q15, q31 and Q4.27
  (section 5).
- The harness, the C ABI's sections, the notebooks and the guide's pages (section 6).

Not in it:

- CatTools' own stages. What the line serves of them, and what it does not, is section 2.2's.
- A tap's gain and pan inside the multitap: they are `mix`'s (H5, H9). A pan stage is an issue
  of its own after CH.
- A tap's time at signal rate. A call names a control by its stage and its unit, so one stage
  takes one control of `unit::frames`, not `Taps` of them; a time that moves every frame is
  `feedback_delay`'s controlled form, or a stage over the public line.
- More taps than a design of 512 bytes holds (section 4.2).
- A crossfade between two times for a tap. `delay_line` has it; the multitap glides (H4).
- A read chosen at run time and a count of taps in use set at run time, both of which
  tap.multitap~ has (`set_interp`, `set_taps`): the read is in the type and every tap is read.
- A unit for a transposition (issue 133).

### 2.2 Sources

- The issue itself, tap/catenae#130, and what it names in TapTools at `a2b2260`:
  `include/taptools/delay.h`, whose `multitap` is one channel in and two out, up to 100 taps
  (`k_max_taps`), each a time in milliseconds, a linear gain and an equal-power pan, each ramped
  linearly frame by frame, the pan's cosine and sine taken every frame, with no feedback and no
  dry path, read truncated or Hermite; it reads before it writes, so its least times are 1 frame
  and 2.5, and the multitap reaches lower. `scrub.h`, up to six windowed grains over one
  captured line at moving fractional positions, with a freeze that stops the write; and
  `stammer.h`, slices at whole positions.
- CatTools at `70105a4`, by its files as the audit read them (finding 5; `audit/checks.sh`,
  `cattools`):

  | File | What it keeps | Whether `line<S, Ch>` holds it |
  |---|---|---|
  | `scrub.h` | One line of `Ch` channels on a backing, written and then read by its own Hermite read, at positions that count forward and cross the seam; a freeze skips the write. | Yes. The audit's behaviour reviewer moved it onto the line over the public surface alone, one modulo in place of four. Its bits move, by up to 4.4e-16 in `double` and 2.4e-7 in `float`, since the line's weights are not TapTools' order of operations; CatTools pins each `double` object against TapTools at 1e-12, so the port stays inside CatTools' gate. |
  | `stammer.h` | A backing read at whole frames, "as it was written": no Hermite read. It writes a computed value. | Yes, by a truncated read or by `frame`; nothing of the weights is used. Not ported. |
  | `airport.h` | Lanes on a backing, read at whole frames. | By `frame` and `after`; each lane a line. Not ported. |
  | `plate_reverb.h` | Many lines of power-of-two lengths carved from one backing, with a type of its own called `line` (an offset and a mask), whole-frame taps and a linear read in another order of operations. | Not as it stands: one backing is one line here, and its linear read's bits would move. Not ported. |
  | `diffuseur.h` | Loops that are `std::array<S, capacity>` in its state, sized by its type, with a Hermite read. | No. A line cannot view storage inside the state that holds it, since a copied state would view the old one; the stage would have to take a backing first. |

  There is no `pitchaccum` stage in CatTools at that commit. So one stage outside, not three,
  writes today the Hermite read over a backing that the line replaces; three more keep whole
  frames on a backing and can sit on a line or not, as their authors choose.
- A tapped delay line, one line read at several fixed times and the reads weighted and summed:
  J. A. Moorer, "About This Reverberation Business", Computer Music Journal 3(2), 1979, where it
  makes a room's early reflections; and J. O. Smith III, *Physical Audio Signal Processing*,
  W3K Publishing, 2010, "Tapped Delay Line (TDL)".
- The reads: R. G. Keys, "Cubic convolution interpolation for digital image processing", IEEE
  Transactions on Acoustics, Speech and Signal Processing 29(6), 1981, at a = -1/2, and T. I.
  Laakso, V. Välimäki, M. Karjalainen and U. K. Laine, "Splitting the Unit Delay", IEEE Signal
  Processing Magazine 13(1), 1996, as `docs/design/caller_storage.md` section 2.2 cites them.
  No read here is new: they are `delay_line`'s weights.
- A read point that moves: J. Dattorro, "Effect Design, Part 2: Delay-Line Modulation and
  Chorus", Journal of the Audio Engineering Society 45(10), 1997; and the glide of
  `docs/design/feedback_delay.md` section 4, which the multitap takes whole.
- Prior art `docs/design/caller_storage.md` already weighed: D. A. Jaffe and J. O. Smith III,
  US patent 5,781,461, "Digital signal processing system and method for generating musical
  legato using multitap delay line with crossfader". By that section's reckoning its term ended
  in 2016 at the latest, and the multitap here does not crossfade. That search was made for a
  crossfaded read. No search has been made for a multitap whose taps glide (section 12).
- The library itself: D34, D49 and D54 (a state is a plain aggregate, all zeros not yet reset; a
  configuration is at most 512 bytes), D67's backing, `delay_line.h` and `feedback_delay.h` as
  they stand at `9f0203a`, and `mix.h`, whose matrix ramps in every format.

### 2.3 What the work changes

Until now a stage that keeps a line has written its own: where the next frame goes, the wrap
around the end, how far behind the newest frame a read may reach, and the sum of its weights'
products. The library has two such stages and wrote it twice. After the first part there is one,
public, and each of the two is a stage's own arithmetic over it; an author outside has the same
(section 3.7). No contract of a stage, a chain or a backing changes: a stage with a line still
declares `backing_value`, `backing_size()` and `reset(state&, span<backing_value>)`, and the line
is a member of its state. No `check::` code is added (section 3.4).

Two names that are public today move to the line's header and keep their spelling
(`delay_read`, `delay_line_read`), and what was private becomes public under new names (section
3.3). `delay_line.h` and `feedback_delay.h` include the new header, so a source that includes
either compiles as it did, with one exception: a source that writes `using namespace catenae;`
and has a `line` of its own finds the name ambiguous. None in the tree or in CatTools is written
so (the audit's note 40).

## 3. The line

### 3.1 What is written twice today

`delay_line` writes a frame and then reads; `feedback_delay` reads a chunk and then writes it,
since what it writes holds what it read. Each has its own form of the same three things
(`include/catenae/delay_line.h`, `include/catenae/feedback_delay.h`):

| | `delay_line` | `feedback_delay` |
|---|---|---|
| The state's view | `line`, `length`, `write` | `line`, `length`, `write` |
| The oldest frame a read takes | `oldest()`: `w - (frames + k_lead)`, wrapped, `w` the frame just written | in `read_at()`: `w - (frames + k_span)`, wrapped, `w` a frame not yet written |
| The sum | `read_at()`, the exact sum, rounded later by `output()` | `tap_sum()`, rounded at once |
| The frames past the longest time | `k_delay_reach`: 1, 2, 3 | `k_feedback_span`: 0, 1, 2 |
| The least time | `k_delay_least`: 0, 0, 1 | `k_feedback_least`: `Chunk`, `Chunk`, `Chunk + 1` |

`k_lead` and `k_feedback_span` are one number, and the two sums are one loop. The two columns
differ only in the frame a time is counted from (section 3.3).

### 3.2 Its type

(H2, H6, H16.) In `catenae/line.h`, as `line.patch` has it:

```cpp
template <typename S, std::size_t Ch>
struct line {
    using value_type = storage_t<S>;
    using sum_type   = /* S in float and double; std::int64_t in fixed point */;

    value_type*   values; // the backing, frame-interleaved; null until bound
    std::uint32_t length; // the frames it holds
    std::uint32_t write;  // the frame the next push writes

    // The values `frames` frames are, or the largest std::size_t where that passes it.
    static constexpr std::size_t values_for(std::size_t frames) noexcept;

    // Views the first `frames` frames of `backing`, empties them, and writes next at frame 0.
    void bind(span<value_type> backing, std::uint32_t frames) noexcept;

    // The frame after `index`, around the end; the frame before it, around the start
    // (`before(write)` is the newest frame held); a frame's `Ch` values.
    constexpr std::uint32_t after(std::uint32_t index) const noexcept;
    constexpr std::uint32_t before(std::uint32_t index) const noexcept;
    value_type*             frame(std::uint32_t index) const noexcept;

    // Writes one frame and returns where; the next is written after it.
    std::uint32_t push(const value_type* frame) noexcept;

    // Read `r` of channel `c`, its time counted back from frame `from`: the exact sum of its
    // weights' products (in fixed point in Q1.30 of the value), and the sum as a value.
    template <delay_read Read>
    sum_type sum(const delay_line_read<S, Read>& r, std::uint32_t from, std::size_t c) const noexcept;
    template <delay_read Read>
    value_type read(const delay_line_read<S, Read>& r, std::uint32_t from, std::size_t c) const noexcept;
    static value_type rounded(sum_type sum) noexcept;
};
```

Beside it, free of `S` and `Ch`:

```cpp
template <delay_read Read> inline constexpr std::uint32_t delay_read_points;  // 1, 2, 4
template <delay_read Read> inline constexpr std::uint32_t delay_read_before;  // 0, 1, 2
template <delay_read Read> inline constexpr std::uint32_t delay_read_after;   // 0, 0, 1
template <delay_read Read> inline constexpr std::uint32_t delay_read_longest; // 2^32 - 2 - before

// The frames a line holds for reads to `longest` frames behind the newest frame it holds.
template <delay_read Read> constexpr std::uint32_t line_frames_for(std::uint32_t longest) noexcept;

// The least and the most whole time a read may have, its time counted from a frame that stands
// `ahead` frames after the newest frame the line holds (0 the frame pushed, 1 `write`, negative
// an older frame).
template <delay_read Read> constexpr std::uint32_t line_least_frames(std::int32_t ahead) noexcept;
template <delay_read Read>
constexpr std::uint32_t line_most_frames(std::uint32_t length, std::int32_t ahead) noexcept;

// The read at `frames` and `fraction`: its weights, oldest frame first.
template <typename S, delay_read Read>
constexpr delay_line_read<S, Read> delay_weights(std::uint32_t frames, /* S, or Q0.32 */ fraction) noexcept;
```

The line is an aggregate of a pointer and two 32-bit words, trivially copyable, with no
constructor: 16 bytes on the host and 12 on the four Cortex-M keys (`measure 1`; the audit's
note 39). All zeros it views nothing, which is a state not yet reset (D49). A state holds it as
a member, and a copy of that state shares its line, as a copy of a state with a backing does
today.

`push` is `delay_line`'s `write_frame`. `frame`, `after` and `before` are for a stage whose
write is not a copy of a frame, or that does not write: a stage that freezes does not push, the
line holds what it held, and `before(write)` is still the newest frame (H2; the audit's finding
13, item 5). A stage that computes each value it writes may write through `frame` or through
`values`, steps with `after`, and stores `write` when its chunk is done; no member commits it,
so `write < length` is that stage's to keep, and `after` gives nothing else. `feedback_delay` in
the patch writes through `values`, which is the form counted (section 3.5; finding 13, items 1
and 6).

`sum` is the exact sum, which `delay_line` fades before it rounds; `read` is the sum as a value,
a truncated read's a copy; `rounded` is the one rounding, half up by 30 bits and saturated, in
fixed point, and the value itself in `float` and `double`. They are the two stages' arithmetic,
moved, with no operation reordered. `Read` is deduced from `r`, so a stage's template writes
`line.read(r, from, c)` with no `template` keyword, and neither stage has one (finding 14). The
frame the read takes first is private (`oldest_in`, which takes the caller's copy of the
length).

`longest<Read>()`, which the first draft showed as a member, is gone: it was the wrong bound for
a stage that reads a chunk at a time (the audit's finding 4). `line_most_frames` takes the frame
the time is counted from.

### 3.3 A read's time, its numbers, the rule and the weights

A read is a `delay_line_read<S, Read>`, as today: whole frames, a fraction, and the weights,
oldest frame first. It takes `delay_read_points<Read>` frames, from `from - frames - before` to
`from - frames + after`:

| `Read` | `delay_read_points` | `delay_read_before` | `delay_read_after` |
|---|---:|---:|---:|
| `truncated` | 1 | 0 | 0 |
| `linear` | 2 | 1 | 0 |
| `hermite` | 4 | 2 | 1 |

They are public constants (no `k_`, D30), defined in the line's header and not as aliases of a
private name; `detail::k_delay_taps`, `k_delay_reach`, `k_delay_least` and `k_feedback_span`,
each of which is one of them or one of them and 1, are gone (finding 13, item 3).

**The rule.** A read's time is counted back from a frame the stage names, `from`. Let h be the
frames `from` stands after the newest frame the line holds: 0 for the frame `push` just
returned, 1 for `write`, the frame not yet written, and negative for an older frame. Then
(finding 10; `measure 5`: every `from` of every line of 1 to 17 frames, three reads, four
formats, 754,120 reads against a history with no ring, 0 failed):

- the read is of frames the line holds if and only if `frames >= after + h` and
  `frames + before <= length - 1 + h`;
- its arithmetic stays inside the backing if and only if `frames + before <= length`.

They are two things. The second is the memory's bound, and is what the line's audit check sees
(section 3.4). The first is the stage's to hold, and `line_least_frames<Read>(h)` and
`line_most_frames<Read>(length, h)` are its two ends: `max(0, after + h)` and
`length - 1 - before + h`. A stage that reads over a span of frames takes each end at its worse
h:

| The stage | `from` | The least time | The most |
|---|---|---|---|
| `delay_line` | the frame just pushed, h = 0 | `after` | `length - 1 - before` |
| `feedback_delay` | `write` stepped on through a chunk not yet written, h from 1 to `Chunk` | `Chunk + after` | `length - before` |
| the multitap, tap by tap | a frame of a chunk already pushed, h from `-(Chunk - 1)` to 0 | `after` | `length - before - Chunk` |

`line_frames_for<Read>(longest)` is `longest + before + 1`, the frames a line holds for reads to
`longest` counted from the frame pushed. It is `delay_line`'s `longest_frames + reach`;
`feedback_delay` asks it for `longest_frames - 1`, its `longest_frames + span`; and the multitap
for `longest_frames + Chunk - 1`. Neither stage's `backing_size()` changes. Its argument is at
most `delay_read_longest<Read>`, 2^32 - 2 less `before`: past that the count does not fit 32
bits, which `bind` takes. A designer refuses a longest time past it, as `delay_line`'s does in
the patch, and the function checks it at the audit level (finding 11, the second of its two
ways).

**The weights.** `delay_weights<S, Read>(frames, fraction)` is the read at that time, its
weights in the format from a fraction on [0, 1], or in Q1.30 from a Q0.32 fraction in fixed
point. It is `detail::delay_float_weights` and `detail::delay_fixed_weights` under one name,
`constexpr`, with no maths library, so a stage whose read point moves makes its weights every
frame, as `feedback_delay` does while it glides. A fraction of exactly 1 is in the domain in
`float` and `double`, where the weights are exact, (0, 1, 0, 0) for Hermite: a Q0.32 fraction of
0xFFFFFFC0 or more is 1 as a `float`, and `feedback_delay`'s glide passes it (finding 16).

A `delay_line_read` is an aggregate, and a stage may fill its weights itself. The line's card
states the bound the exact sum then needs: in fixed point, weights in Q1.30 whose magnitudes sum
to at most 4, for a value of 32 bits; past that the `int64` sum overflows. Weights from
`delay_weights` sum to 1 and are inside it.

**A position that counts forward** is a time counted back from another frame. For the read at
frame p and a fraction g past it: for g in (0, 1), `from = after(p)`, 0 whole frames and the
fraction 1 - g; for g = 0, and for a truncated read, `from = p`, 0 whole frames and the fraction
0 (finding 9; `measure 5`: with frame p holding 8000 and the next 9000, g = 1/2 reads 8500.0 and
g = 0 reads 8000.0, in `double` and in q31). tap.scrub~'s grains are that. For a Hermite read
the frames it takes must be held: the two before p and the two after it.

### 3.4 What the line checks

(H14.) At the audit level, each by `check_audit` with `check::index_out_of_range`, the code the
library's own index checks have, so no code is added:

| Member | What it checks |
|---|---|
| `sum`, `read` | the line is bound; `from` is a frame of it; the channel is one of `Ch`; `frames + before <= length` |
| `push` | the line is bound and `write` is a frame of it |
| `bind` | `frames` is not 0, and the backing holds that many frames |
| `after`, `before` | the index is a frame of the line |
| `frame` | the line is bound and the index is a frame of it |
| `line_frames_for` | `longest <= delay_read_longest<Read>` |
| `line_most_frames` | the line is long enough for the read at that `ahead` |

Both stages' batteries pass over the patch at the audit level (section 3.5), so no stage of the
library fails one.

At the boundary level the line checks nothing, as no stage's kernel does (D27), and its read has
no clamp. A stage holds a time to its line where the time enters: a design's at the reset and
where it is taken up, a control's each frame, a gliding point's each frame.
`line_least_frames` and `line_most_frames` are the bounds it holds it to. That is what both
stages do today (`delay_line::clamped`, `feedback_delay::held_read`), and what the guide's page
shows an author.

Two misuses are inside the memory, and no check at either level can see them, since the line
does not know which frame `from` is (finding 12): a read whose frames cross the write point of a
line that is not being written in step, and a read of `frames + before == length` counted from
the frame just pushed, which returns that frame. They are the first half of the rule, the
stage's.

So at the boundary level a stage outside the library that passes a time it has not held to the
line reads outside its backing. That is the same promise any stage's author makes about its own
indices; it is an assumption of use, with a number, in `docs/assumptions.md`.

What a clamp would cost was the audit's to measure (its note 38, the stage reviewer's programs,
which do not survive): on the host 2 instructions a read, +3.8 % on `delay_line`'s shape at
rest, past the gate's 3 %, and +12.7 % on eight truncated taps; and a clamp of the time alone
does not make a read safe, since `from`, the channel and a line not bound remain.

### 3.5 The two stages over it

`line.patch` is the change, over `9f0203a`: the line beside the weights in `delay_line.h` (its
own header in the pull request), `delay_line`'s `oldest`, `read_at`, `write_frame` and `output`
gone and its state's three members one `line`, and `feedback_delay`'s `read_at` and `tap_sum`
gone the same way, each stage's bounds the line's functions.

**Every output bit is the same.** Both stages' batteries pass over the patch at the boundary
level and at the audit level, 56 and 82 tests (`catenae_tests_delay_line`,
`catenae_tests_feedback_delay`; 11 of the 82 are the DC blocker's and touch no line). They
compare every value with a model written from the requirements, in `float`, `double`, q15, q31
and Q4.27. Each of the ratchet's rows of the two stages prints the checksum it printed before.

**The rows.** The two stages have 29 gated rows on each QEMU key, 25 and the four designers'
`callmax_design_*`, and 25 on the host. Counted before the patch and after it by the ratchet's
own script (`line_table.py`, over `line_counts/`; packets on Hexagon):

| Key | Rows | Same checksum | Rows that move | Largest fall | Largest rise | Past 3 % of the baseline, before | after |
|---|---:|---:|---:|---|---|---:|---:|
| m4-softfp | 29 | 29 | 5 | -0.00 %, `delay_line_hermite_q31` | +0.00 %, `feedback_delay_svf_f32` | 0 | 0 |
| m4f | 29 | 29 | 9 | -0.01 %, `delay_line_hermite_fade_f32` | +0.02 %, `delay_line_hermite_f32` | 0 | 0 |
| m33 | 29 | 29 | 15 | -0.00 %, `delay_line_hermite_q31` | +0.69 %, `delay_line_hermite_fade_f32` | 0 | 0 |
| m55 | 29 | 29 | 21 | -0.06 %, `delay_line_hermite_fade_f32` | +0.00 %, `delay_line_hermite_q15` | 0 | 0 |
| hexagon | 29 | 29 | 22 | -12.74 %, `feedback_delay_truncated_f32` | +5.79 %, `delay_line_truncated_f32` | 0 | 4 |
| host | 25 | 25 | 23 | -2.66 %, `delay_line_hermite_fade_f32` | +1.44 %, `delay_line_linear_f32` | 0 | 0 |

The four designers' rows do not move on any key. The gate compares with `bench/baselines.json`,
so each row's place against its baseline is what matters. Before the patch no row on any key is
past 3 % of its baseline. After it, the rows more than 2 % from theirs:

| Key | Row | Baseline | Before | against it | After | against it | |
|---|---|---:|---:|---:|---:|---:|---|
| hexagon | `delay_line_hermite_fade_f32` | 3,178,098 | 3,178,098 | +0.00 % | 3,050,140 | -4.03 % | past the gate |
| hexagon | `delay_line_hermite_q15` | 2,290,602 | 2,290,602 | +0.00 % | 2,225,604 | -2.84 % | |
| hexagon | `delay_line_hermite_three_f32` | 5,045,420 | 5,045,420 | +0.00 % | 4,784,574 | -5.17 % | past the gate |
| hexagon | `delay_line_linear_f32` | 1,366,708 | 1,366,708 | +0.00 % | 1,334,707 | -2.34 % | |
| hexagon | `delay_line_linear_fade_f32` | 2,402,752 | 2,402,752 | +0.00 % | 2,463,745 | +2.54 % | |
| hexagon | `delay_line_truncated_f32` | 845,693 | 845,693 | +0.00 % | 894,668 | +5.79 % | past the gate |
| hexagon | `delay_line_truncated_fade_f32` | 1,310,822 | 1,310,822 | +0.00 % | 1,343,796 | +2.52 % | |
| hexagon | `feedback_delay_svf_f32` | 9,083,056 | 8,842,054 | -2.65 % | 8,844,056 | -2.63 % | |
| hexagon | `feedback_delay_truncated_f32` | 1,954,617 | 1,954,617 | +0.00 % | 1,705,617 | -12.74 % | past the gate |
| host | `delay_line_hermite_fade_f32` | 9,939,498 | 9,940,498 | +0.01 % | 9,676,547 | -2.65 % | |

On the four Cortex-M keys no row is more than 0.69 % from where it was. On Hexagon four rows
pass the gate: three fall, which the gate fails by design and which are recorded again, and one
rises, `delay_line_truncated_f32`, by 5.79 %. The audited patch moved one Hexagon row past the
gate, the last of these; the surface as settled, with its checks and its bounds as functions,
moves four. Hexagon's clang gives the same operations other code in a member of another type.
The rise is section 11's first stop and section 9's item 14: the first pull request brings it
back with no bit moving, or brings its count to the maintainer.

**The probes.** The three probe sets of the two stages, `delay_line`, `feedback_delay` and
`feedback_delay_fixed`, measured by `scripts/ceilings.py`'s own functions before the patch and
after it (`line_table.py`): 72 figures a Cortex-M key and 39 on Hexagon, of which 14 to 16 move
on a Cortex-M key and 6 on Hexagon. What passes or reaches a ceiling over the patch:

| Key | Set | Figure | Before | After | Ceiling | |
|---|---|---|---:|---:|---:|---|
| m4-softfp, m4f | `delay_line` | `code.reset` | 372 | 386 | 384 | above |
| m4-softfp, m4f | `delay_line` | `stack.reset`, static and measured | 116 | 124 | 120 | above |
| m4-softfp, m4f | `feedback_delay`, `feedback_delay_fixed` | `stack.reset`, static and measured | 76 | 84 | 80 | above |
| m33, m55 | `delay_line` | `stack.reset`, static and measured | 120 | 128 | 128 | at the ceiling |
| m33, m55 | `feedback_delay`, `feedback_delay_fixed` | `stack.reset`, static and measured | 80 | 88 | 88 | at the ceiling |

Hexagon has nothing above. Three figures of `feedback_delay_fixed` are above their ceilings
before the patch too, on the M4 without an FPU and on the M55: they are pull request 146's own,
from its last commit, and are recorded again there.

**The reset's frame.** Over the patch the reset of each stage takes 8 bytes more stack on the
four Cortex-M keys: the state is emptied before the line is bound, so the backing's size is kept
across the first `memset`, and one more register is saved. Two other orders were measured on the
M4F and neither brings the frame back (the sketch's `README.md`, "The reset's frame"): `bind`'s
three stores ahead of its loop leave the stack at 124, 84 and 84 and take `delay_line`'s
`code.reset` to 382, under its ceiling; a local line bound first and stored after the state is
emptied takes the stack to 132, 92 and 92. So the first pull request records `stack.reset` again
for the three sets on the four Cortex-M keys, and `delay_line`'s `code.reset` on the two M4 keys
unless the first of those orders is taken, each with this as its reason (section 11).

**The link gate.** `link_gate.DelayLineImageHasNoSoftwareDouble`, `FeedbackDelayImage...` and
`FeedbackDelayFixedImage...` pass before the patch and after it on the four Cortex-M keys;
Hexagon has no such test.

### 3.6 A kernel's copy of the line

`sum` loads the line's length once a call. A loop over reads written through the state loads the
line's pointer and length again for every read wherever a store may alias them, which the
audit's stage reviewer read in the M4F's code in q31 and Q4.27 (finding 15). So the line's card
and its page say that a kernel may work on a local copy of the line and store `write` back, and
why; the copy is 12 or 16 bytes. The sentence the first draft had, that a stage over the line
gets the caller's copy of the length without knowing, was true inside one read only, and is
gone. The two stages read through their state in the patch, which is the form counted and whose
rows do not move on the Cortex-M keys; the sketch's multitap works on a copy.

What the copy buys is the compiler's to say, and this revision measured it on the multitap, in
`float` (the sketch's `README.md`, "The kernel's copy"; eight Hermite taps at rest, tap by tap,
instructions a frame, packets on Hexagon):

| The kernel reads the line through | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| one copy, made in the kernel or made by `run` and passed in | 2769.8 | 239.4 | 239.4 | 247.3 | 111.0 |
| a copy of `run`'s copy, made for each chunk | 2752.9 | 207.1 | 207.2 | 215.2 | 111.2 |

Read through the state itself the M4F counts 239.4 too: in `float` one copy gains nothing there.
GCC 13 for the Cortex-M keeps the second copy's pointer and length in registers through a tap's
reads and not the first's, with the same bits; Hexagon's clang counts the two within 3.5 % of
each other on every workload. The sketch's multitap holds the second form, and section 4.8 is
counted with it. It is a code generator's effect and not the design's: the form the multitap
lands with is the one its pull request's Bench run counts least, and the card promises nothing
of it (section 9, item 13).

### 3.7 What an author outside writes

A stage over the line declares its backing as any does, holds a `line<S, Ch>` in its state,
binds it in its reset, holds its times by `line_least_frames` and `line_most_frames`, and reads
with weights it makes: nothing of `catenae::detail`. The audit's stage reviewer wrote such a
stage over the audited surface, a line that freezes and a read point that moves at any rate
either way, through the library's chain in five formats; and the behaviour reviewer moved
CatTools' `scrub.h` onto it (section 2.2). The three things that stage met are settled here:
the bound for a frame it names, `before`, and `write` as the stage's to keep.

The proof that lands is the outside project (`tests/consumer/`, which `check_detail.py` holds to
the public surface): it gains a second stage, over the line, with a freeze and a read point of
its own, through the generic harness. `examples/` gains one of the reader's own beside the
amplifier and the ring modulator (section 6.3).

Inside catenae's namespace a member written `line<S, Ch> line;` does not compile under GCC
("changes meaning of 'line'"), and does under Clang. Both stages declare the member through an
alias, `line_type`; the patch still has `feedback_delay`'s qualified, `catenae::line<S, Ch>`,
which the pull request changes to the alias (note 40).

### 3.8 The surface the freeze takes in

(H16.) Inside C9's freeze, and no longer provisional once it lands:

- `line<S, Ch>`: an aggregate; its members `values`, `length` and `write`, which a stage reads
  and assigns; `value_type` and `sum_type`; `values_for`, `bind`, `after`, `before`, `frame`,
  `push`, `sum`, `read` and `rounded`.
- Its layout's two sizes, 12 bytes where a pointer is 32 bits and 16 where it is 64, and that
  all zeros it views nothing.
- The exact sum's format: the value's own in `float` and `double`; in fixed point an `int64` in
  Q1.30 of the value, rounded once, half up, and saturated by `rounded`. So Q1.30 weights are
  surface.
- `delay_read`, `delay_line_read<S, Read>`, `delay_read_points`, `delay_read_before`,
  `delay_read_after`, `delay_read_longest`, `line_frames_for`, `line_least_frames`,
  `line_most_frames` and `delay_weights`.
- The audit checks of section 3.4 and their code.

No other state's fields are documented surface; the line's are, because a stage that computes
what it writes needs them.

## 4. The multitap

### 4.1 Its type

(H3, H15.) `multitap<S, Ch, Taps, Read = delay_read::hermite, Chunk = 64>` in
`catenae/multitap.h`: `Ch` channels in and `Taps x Ch` out (H5), a frame out the frame each tap
reads, tap by tap: channel `t Ch + c` is tap t's channel c. `Chunk`, from 1 to 65,536, is the
most frames it writes before it reads them (section 4.3). It is not in place. Its design is
`multitap_design<S, Taps, Read>`, made by `from_spec()` from a `multitap_spec<S, Taps>`, in the
stage's own type, and `set_design()` between calls changes any tap's time.

Each tap's output is its input, late. A tap at rest is `delay_line`'s read at that time, bit for
bit, at any time both designers accept (`measure 2`: 8 taps over 30,000 frames against 8 delay
lines, in each read and each order in `float` and Hermite in `double`, 0 values differ). The
times only one accepts are section 4.2's.

### 4.2 Its design, by value

(H3, H13.) A `multitap_spec<S, Taps>` is an aggregate of three members:

| Member | What it is |
|---|---|
| `taps` | `std::array<tap_time<S>, Taps>`, each a tap's time: `frames`, whole frames, and `fraction`, on [0, 1) in `float` and `double` and a `std::uint32_t` counting 2^-32 frames in fixed point, as `delay_line_spec`'s |
| `longest_frames` | the longest whole time its states are bound for |
| `glide_frames` | how long a glide to one of these times lasts; 0 jumps |

It has a `with_<member>()` for each of the three, by the library's rule; one tap of a spec is
set by assigning `spec.taps[t]`, the spec being an aggregate (section 9, item 5).

The design holds its spec and the glide's words, and nothing else. It does not hold each tap's
weights, as `delay_line`'s design holds its one read's: they are made into the state where a
design is taken up, for the taps whose time is new, by `delay_weights`. That choice is what the
512 bytes buy (`measure 1`):

| | Bytes at 8 taps | at 16 | The most taps under 512 bytes |
|---|---:|---:|---:|
| `float` | 80 | 144 | 62 (512 bytes) |
| `double` | 152 | 280 | 30 (504 bytes) |
| q15, q31 and Q4.27, whose glide's words are 12 bytes | 84 | 148 | 61 (508 bytes) |
| `float`, Hermite, were it to hold a `delay_line_read` a tap | | 400 | 20 (496 bytes) |
| `double`, Hermite, the same | | | 10 (504 bytes) |

The `float` design is 512 bytes at 62 taps with no byte to spare, so the library's design holds
exactly these and what its card reports besides is computed (finding 21). A `multitap` whose
design passes 512 bytes does not compile, by an assert of the multitap's own ahead of the
library's general one, whose message says how many taps its format holds: 62, 30 or 61 (H3;
note 45). `mix_design<float, 62, 2>` is 500 bytes and by value, so the mix that follows the
largest `float` multitap of one channel fits; `mix_design<float, 64, 2>` is held by view
(`measure 1`), which is what follows 32 stereo taps or more.

`from_spec()` refuses, as `feedback_delay`'s designer does and with its statuses (H13;
`measure 9`):

| What | Status |
|---|---|
| a fraction outside [0, 1), or not a number | `invalid_argument` |
| a `glide_frames` past 2^24 | `out_of_range` |
| a `longest_frames` past 2^31 - 1 less the read's `before`, which is what the Q32.32 point holds, in every format | `out_of_range` |
| a time under the read's least, 0 frames or 1 for Hermite | `out_of_range` |
| a time past `longest_frames`, a fraction at the longest time among them | `out_of_range` |

A truncated read's fraction is accepted and dropped. The two places where `delay_line`'s
designer differs are those two: it accepts a fraction at the longest time, and refuses a
truncated read's fraction. `feedback_delay`'s bound in fixed point, 8,388,607 frames, is Q23.8's,
its control's format, and is not the multitap's.

### 4.3 Its line, its state and a call

One line is its backing: `line_frames_for<Read>(longest_frames + Chunk - 1)` frames of `Ch`
values, which is `delay_line`'s size for the same longest time and `Chunk - 1` frames, whatever
`Taps` is and whichever order the stage reads in (H15). At a longest time of 9,600 frames, a
Hermite read and one channel it is 9,666 values, and a `delay_line`'s 9,603 (`measure 1`). That
is the issue's point: eight `delay_line` beside each other write the input into eight lines.

Its state is the line, the count of taps gliding, and for each tap the read point (a signed
Q32.32 word), the time it glides to, its speed, the two words of its own glide (H10), whether it
is gliding, and the read it rests at with its weights: 48 bytes a tap in `float` with a
truncated or a linear read, 56 with Hermite, and 96 in `double` with Hermite; 472 and 792 bytes
for eight Hermite taps of one channel (`measure 1`). It has no workspace.

A call first takes up the design: a tap whose time in it is not the time the tap rests at or
glides to is given that time and the design's glide; no other tap is touched. A design taken up
by a call of no frames counts, and a tap set to glide over no distance reads one frame at its
point's weights and not the design's, which can move that frame's last bits in `double`, as it
does in `feedback_delay` (note 37). Then the call writes and reads, in one of two orders:

- **Frame by frame**: each frame is pushed and then read at every tap.
- **Tap by tap**: up to `Chunk` frames are pushed, and then each tap reads them all, the first
  tap's every frame and then the second's.

Either way each frame is in the line before any tap reads it, so a truncated or a linear tap's
least time is 0 frames and a Hermite tap's 1, as `delay_line`'s. Tap by tap, a chunk's first
frame is read when its last has been written, which is why the line is `Chunk - 1` frames
longer; with it a frame shorter a truncated read fails on finite input, and it is never a frame
too few (the audit's note 35).

The two orders write the same values (`measure 4`: eight stereo taps, three of them gliding
twice, at a chunk of 64 in each read, at a chunk of 7, and in `double`, 0 values differ; and
each pair of counted workloads prints one checksum on every key). So the order is not contract
(H15), and `backing_size()` does not depend on it. "The same values" does not reach a NaN's sign
or payload: the audit found values that are NaN in both orders with different bits at `-O2`,
all Hermite (note 36), and the battery compares two NaNs as equal.

The stage chooses by its read, on section 4.8's counts: a truncated read frame by frame, a
linear read frame by frame, a Hermite read tap by tap.

**The hold.** Every time is held to the line the state holds, not to a design's
`longest_frames`: to `line_least_frames<Read>(0)` and to
`line_most_frames<Read>(length, -(Chunk - 1))`, which is `length - before - Chunk`, where a
design is taken up and on each frame a tap glides (the audit's finding 4). A state bound for one
longest time and then given a design with a longer one reads at its line's most and not outside
it (`measure 6`: a line bound for 100 frames, then a design with a longest of 5,000 and the tap
at 4,000, read tap by tap at a chunk of 64: 0 of 3,900 values are not the input 100 frames back,
in each read, under the address sanitizer). The card has `delay_line`'s row for a design whose
longest is not the one bound.

### 4.4 The glide

(H4, H10.) A tap whose time in a new design is not the time it rests at or glides to starts a
glide from where its read point is, at the speed it has: `docs/design/feedback_delay.md` section
4, whole. The read point moves by the critically damped second-order step, its position and its
speed continuous; while it moves the pitch of what the tap reads bends, down as the time grows
and up as it shrinks; it ends on the frame where its error and its speed are both under 2^-20
frames, and the tap rests at the design's weights again.

Each tap glides alone, on its own state, and that holds for the glide's length too: a tap keeps
the two words its glide started with, and a design's `glide_frames` reaches a tap only in the
design that gives that tap a new time (H10). A design whose `glide_frames` is 0 jumps the taps
whose time is new and no other. Taps may cross. `measure 7`: tap 0 from 9,000 to 1,000 frames at
a `glide_frames` of 480 rests 1,893 frames after in `float` and 1,892 in `double`; with tap 1
given a new time 72 frames in, at a `glide_frames` of 48,000, of 4,800 or of 0, tap 0 rests on
the same frame and 0 of its 300,000 values differ, and tap 1 rests 170,857 frames after its own
change (170,818 in `double`), 17,746, and 1.

**One tap's own corner.** What remains is one tap given a new time with a new length in the
middle of its own glide, which is `feedback_delay`'s corner (CAT-FEEDBACK-DELAY-008): its speed,
right for the short glide, is carried into the long one, and its point runs past the line's
end. The point is held, so the tap reads at its least time, 0 frames or 1, the input itself,
until the point returns, and then leaves with a kink of pitch. The glide does not stop there.
`measure 8`, a tap from 9,000 to 3,000 frames, then 3,001 with a new length:

| `glide_frames`, then | Frames in | The point reaches | At its least time for | Rests after the change |
|---|---:|---:|---:|---:|
| 1,000, then 48,000 | 142 | -32,605.6 frames | 36,673 frames | 200,030 frames |
| 480, then 4,800 | 72 | -2,052.8 | 1,520 | 19,348 |
| 4,800, then 480,000 | 723 | -74,969.2 | 437,093 | 1,919,051 |
| 4,800, then 5,000 | 723 | 3,001.0 | 0 | 18,559 |

The card states it with these numbers. New times alone, at one length, never carry the point
outside the span of its times (the audit: 900 runs).

**The point's word.** The read is held to the line; the Q32.32 word is held too, to
[-2^31, 2^31) frames: the step into the point saturates. Without that a glide of a frame or two
followed by one of 2^20 frames walks the word off its end, a signed overflow on the audio path
for designs `from_spec()` accepts, which is in the library's `feedback_delay` in `float` and
`double` on `main` (the audit's finding 18). `measure 8`, under the undefined-behaviour
sanitizer: a jump of 48,000 frames at a `glide_frames` of 1, then a new time at 2^20 a frame
later: the point runs from 100 frames to 2.14748e+09, held, and the tap rests 5,756,603 frames
after in `float` and 5,746,115 in `double`. The library's stage is fixed first, in a pull
request of its own (H12), and the shared glide carries the fix.

The glide is not written again. Its step, the Q32.32 point and the designer of its two words
leave `feedback_delay.h` and `src/feedback_delay_design.cpp` for a header and a unit of their
own in `detail`, and both stages call them, `feedback_delay`'s bits not moving. That sharing is
not prototyped: the sketch's tap is the step, copied, and calls `detail`'s designer (section
12).

**What the comparison with `feedback_delay` reaches.** A gliding tap's read point, its state, is
`feedback_delay`'s after every call, everywhere (the audit: 36 cases, 0 off). Its output is that
stage's output at no feedback and a mix of all repeats where the point is at or above that
stage's own least time, `Chunk` or `Chunk + 1` frames; under it the two hold at different times
by construction. `measure 3`: one tap gliding from 9,000 frames to 1,000 and, in the middle of
that, to 5,000, run until it rests (by frame 94,080 in `float` and 94,016 in `double`), in each
read in `float` and linear and Hermite in `double`: 0 of 200,000 values differ by a bit. Under
that stage's least time, at the line's ends, for a value not finite and for the sign of a zero,
the battery uses a model of the weights with no ring, as the audit's did (finding 23).

**Beside TapTools' ramp.** tap.multitap~ ramps a tap's time linearly, so it holds one
transposition for the whole ramp and arrives exactly. The glide eases in and out, its fastest
speed 2.44 times a linear ramp's over the same length (`docs/design/feedback_delay.md` 4.3). By
the audit's behaviour reviewer (finding 25; that program does not survive, and the multitap's
notebook measures it again): from 20 ms to 25 ms on a tone of 480 Hz, TapTools at a smoothing
of 20 ms bends by -498 cents; the multitap at a `glide_frames` of 960 by -1,370 cents, and at
2,344 by -494. Matching TapTools' deepest bend takes a glide 2.44 times its smoothing time.
TapTools has one smoothing time for time, gain and pan; here the time's is the multitap's
`glide_frames` and the gains' is `mix`'s `ramp_frames`.

### 4.5 Latency, tail and residue

(H7.) It reports a latency of 0 and declares `has_exact_latency` false, as `feedback_delay`
does: the 0 is nominal. Its card says that each tap's channels are late by that tap's time,
within its read's deviation, which is `delay_line`'s; the design publishes no deviation of its
own (section 9, item 8).

Its tail is `longest_frames` and the read's `before + 1` frames, practical and exact both, a
bound: after that many frames of silence every tap reads silence, wherever a glide is, and a
value that is not finite has left the line. On finite input it is up to a frame long: at a
longest of 300 the last frame that is not silence is frame 300, 300 and 301 for the three reads,
against tails of 301, 302 and 303 (the audit's note 35). It has no feedback, so it has no
residue.

### 4.6 Holders

It has a backing and no control or key, so `named`, `steady` and `parallel` carry it and
`planar_section`, `oversample`, `agc`'s weighting, a detector's filter, `feedback_delay`'s loop
stage, `feeding`, `fed_by` and a generator refuse it, each as it refuses `delay_line`.

### 4.7 The limits its card states

- The reads' limits at rest are `delay_line`'s: the low-pass of a linear or Hermite read at a
  fraction, its overshoot, and the deviation of its delay above half of Nyquist. In fixed point
  a tap's read saturates, as `delay_line`'s does.
- A read that moves has `feedback_delay`'s error, not `delay_line`'s, which never moves one: for
  a point gliding from 2,000 to 4,000 frames, signal to error on a tone of 0.01 cycles a frame is
  28.8 dB truncated, 68.9 linear and 110.9 Hermite (`docs/design/feedback_delay.md` 4.4).
- A glide bends the pitch of that tap alone. A read moving at speed s folds what the line holds
  above 0.5/s, s the speed at which the read crosses the line, |1 - v| for a time moving at v
  frames a frame: a time that shrinks at any speed folds some of the band, and a time that grows
  faster than a frame a frame reads backward and folds only past 2 (the feedback delay's card;
  the audit's finding 24).
- A glide that lengthens a time by more than `glide_frames` / 2.44 reads backward for part of
  it.
- A tap is within 1 % of its goal `glide_frames` after its change and stays gliding, and costs
  as such, for longer: 3.56 to 3.94 times `glide_frames` in `measure 7`'s three glides, and 2.2
  to 4.3 times over the audit's (finding 26).
- A new length in the middle of a tap's own glide can pin the tap at its least time (section
  4.4's table).
- A read point is held to the line the state holds, so a time past it is read at the line's most
  (section 4.3).
- A change of time is never a crossfade here. `delay_line` crossfades.
- Every tap is read every frame: a design has no count of taps in use, and a tap not wanted is
  silenced after it.
- **`mix` after it ramps coefficients, not a pan** (H9). tap.multitap~ ramps the pan's value and
  takes its cosine and sine every frame, so its power is constant through a move. `mix` ramps
  each coefficient linearly: a pan from one side to the other over 960 frames through
  `mix<double, 1, 2>` dips to -3.01 dB at its middle, and from the centre to a side to -0.69 dB
  (`audit/checks.sh`, `pan`). And `mix` has one `ramp_frames` and one count of frames left for
  its whole matrix, so a change to any coefficient starts every coefficient's ramp again: an
  input's gain ramping from 1 to 0 over 960 frames, with another input's gain changed at frame
  480, arrives at frame 1,439 (the same program). What a host does with `mix` as it is: a new
  matrix every 64 frames, ramped over 64 along the equal-power path, holds the power within
  -0.012 dB, and every 256 frames within -0.192 dB (the audit's finding 1; the page's notebook
  measures it again).
- The cost grows with the taps that are gliding, and with `mix` (section 4.8); the memory
  between the multitap and `mix` grows with the taps (section 4.9).

### 4.8 What it costs

Instructions a frame (packets on Hexagon), in `float`, one channel in unless it says stereo,
Hermite unless it says otherwise, the mean of 200 calls of 64 frames that follow 157 calls that
are not counted and fill the line (the audit's finding 27). The workloads are built at the
compiler's default contraction, as `bench/CMakeLists.txt` builds a header stage's, so a key
fuses a multiply-add where its compiler does (finding 7): of the 32 workloads 6 print one
checksum on all five keys, the M33 and the M55 print the M4F's on every one, and the M4 without
an FPU differs from it on 26 and Hexagon on 3 (`count.py`, `table.py`, over
`counts_<key>.json`). The multitap is in each read's chosen order:

| A frame, `float` | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| 1 tap at rest | 352.5 | 33.8 | 33.8 | 34.8 | 16.9 |
| 8 taps at rest, truncated | 77.0 | 82.0 | 82.0 | 96.9 | 14.2 |
| 8 taps at rest, linear | 1300.3 | 161.3 | 169.3 | 166.2 | 61.4 |
| 8 taps at rest, Hermite | 2752.9 | 207.1 | 207.2 | 215.2 | 111.2 |
| 16 taps at rest | 5496.5 | 404.7 | 404.7 | 420.7 | 218.6 |
| 8 taps at rest, stereo in | 5353.9 | 314.4 | 314.4 | 330.5 | 174.4 |
| 8 `delay_line`, a line each, truncated | 137.0 | 159.5 | 159.9 | 159.8 | 35.6 |
| 8 `delay_line`, a line each, linear | 1349.7 | 208.3 | 208.3 | 225.0 | 83.7 |
| 8 `delay_line`, a line each, Hermite | 2760.9 | 233.5 | 233.4 | 242.1 | 104.5 |
| 8 taps, then `mix` to 2 channels | 4096.3 | 245.2 | 244.2 | 250.2 | 167.0 |
| 8 taps summed inside to 2 | 4092.3 | 274.4 | 274.5 | 282.6 | 127.3 |
| 1 tap gliding | 1681.8 | 158.1 | 156.1 | 156.1 | 55.9 |
| 8 taps, 1 gliding | 4076.9 | 325.2 | 325.2 | 332.2 | 152.1 |
| 8 taps, all gliding, truncated | 4821.6 | 876.4 | 875.3 | 877.2 | 272.2 |
| 8 taps, all gliding, linear | 7147.7 | 992.5 | 991.5 | 984.4 | 328.4 |
| 8 taps, all gliding, Hermite | 13344.7 | 1151.8 | 1151.4 | 1151.2 | 438.7 |
| 8 taps, a new time for each before every call | 13626.6 | 1167.4 | 1167.2 | 1167.1 | 440.5 |

**The order** (H15). Fourteen of the shapes are counted in both orders, each pair printing one
checksum on every key:

| Tap by tap over frame by frame | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| 8 at rest, truncated | +48.1 % | +44.1 % | +44.0 % | +30.0 % | +137.9 % |
| 8 at rest, linear | +3.4 % | +13.1 % | +7.8 % | +14.5 % | -7.6 % |
| 8 at rest, Hermite | -0.8 % | -24.3 % | -24.3 % | -29.0 % | -0.5 % |
| 16 at rest | -0.7 % | -21.4 % | -21.4 % | -25.3 % | +0.7 % |
| 1 at rest | +1.4 % | -2.6 % | -2.6 % | -5.5 % | +16.5 % |
| 8 at rest, stereo in | -1.6 % | -31.0 % | -31.0 % | -29.1 % | -1.9 % |
| 8 at rest, then `mix` | -0.7 % | -20.8 % | -21.2 % | -26.0 % | -0.3 % |
| 8 at rest, summed inside | -1.3 % | -19.0 % | -19.0 % | -18.8 % | +2.0 % |
| 8 gliding, truncated | -0.5 % | +0.2 % | +0.3 % | +2.9 % | -0.9 % |
| 8 gliding, linear | +0.3 % | -1.0 % | -0.9 % | -0.1 % | +9.0 % |
| 8 gliding, Hermite | +0.2 % | -1.1 % | -0.3 % | -1.1 % | +5.2 % |
| 1 gliding | +0.6 % | +4.8 % | +3.5 % | +2.2 % | +4.4 % |
| 8 taps, 1 gliding | -1.6 % | -18.7 % | -18.1 % | -16.7 % | +0.8 % |
| 8 taps, a new time each call | +0.2 % | -1.1 % | -0.3 % | -1.0 % | +5.2 % |

A truncated read is cheaper frame by frame on every key, by 30 % to 138 %. A Hermite read at
rest is cheaper tap by tap by 21 % to 31 % where `float` is hardware on a Cortex-M, and within
2 % elsewhere; gliding, the two are within 1.1 % on the Cortex-M keys and tap by tap is 5.2 %
dearer on Hexagon. A linear read at rest is cheaper frame by frame on four keys of five, by
3.4 % to 14.5 %, and 7.6 % dearer on Hexagon; gliding, the two are within 1 % on the Cortex-M
keys and frame by frame is 9 % cheaper on Hexagon. So the linear read is frame by frame.

What each thing adds, from those:

| What it adds, a frame | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| a Hermite tap at rest, tap by tap (16 taps less 8, over 8) | 343.0 | 24.7 | 24.7 | 25.7 | 13.4 |
| a tap of eight, Hermite (8 taps, over 8) | 344.1 | 25.9 | 25.9 | 26.9 | 13.9 |
| a `delay_line` of eight, Hermite (8 lines, over 8) | 345.1 | 29.2 | 29.2 | 30.3 | 13.1 |
| a Hermite tap's glide (8 gliding less 8 at rest, over 8) | 1324.0 | 118.1 | 118.0 | 117.0 | 40.9 |
| a linear tap's glide | 730.9 | 103.9 | 102.8 | 102.3 | 33.4 |
| a truncated tap's glide | 593.1 | 99.3 | 99.2 | 97.5 | 32.3 |
| the `mix` of 8 to 2 (8 taps and `mix`, less 8 taps) | 1343.4 | 38.1 | 37.1 | 35.1 | 55.8 |
| summing inside, tap by tap (summed, less 8 taps) | 1339.4 | 67.3 | 67.4 | 67.5 | 16.1 |
| summing inside, frame by frame | 1372.0 | 65.1 | 65.1 | 45.0 | 13.0 |
| taking up eight new times (a new time each call, less gliding) | 281.9 | 15.7 | 15.8 | 15.9 | 1.8 |

| 8 `delay_line` over the multitap in its order | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| truncated | +77.8 % | +94.6 % | +95.2 % | +64.9 % | +150.8 % |
| linear | +3.8 % | +29.1 % | +23.1 % | +35.4 % | +36.2 % |
| Hermite | +0.3 % | +12.7 % | +12.6 % | +12.5 % | -6.0 % |

| The worst call of 64 frames, a frame of it | m4-softfp | m4f | m33 | m55 | hexagon |
|---|---:|---:|---:|---:|---:|
| 8 taps at rest, truncated | 77.0 | 82.0 | 82.0 | 96.9 | 14.2 |
| 8 taps at rest, linear | 1303.3 | 161.4 | 169.4 | 166.2 | 61.5 |
| 8 taps at rest, Hermite | 2758.1 | 207.7 | 207.7 | 215.8 | 111.4 |
| 8 taps, all gliding, Hermite | 13476.3 | 1155.0 | 1154.6 | 1154.8 | 440.7 |
| 8 taps, a new time for each before every call | 14007.8 | 1195.5 | 1195.3 | 1195.2 | 440.7 |

A design of 8 Hermite taps made from its spec is 2,126, 244, 249, 250 and 261 a call on the five
keys.

So, on the M4F: a Hermite tap of eight at rest is 25.9 instructions a frame against 29.2 for a
`delay_line` of eight, each with a line of its own; a tap that is gliding costs about 118 more
while it glides, the weights and the step, which is the feedback delay's glide; and eight taps
at rest with a `mix` to two channels after them are 245.2. The M4 without an FPU pays for
`float` itself, about thirteen times as much, and is the reason for section 5. Eight Hermite
`delay_line` cost 12.5 % to 12.7 % more than the multitap on the M4F, the M33 and the M55, the
same within 0.3 % on the M4 without an FPU, and 6.0 % less on Hexagon.

**What H5 costs** (H9). The `mix` of eight taps to two channels adds 35.1 to 38.1 instructions a
frame where `float` is hardware on a Cortex-M, 16 % to 18 % of the eight taps, and summing the
same taps inside by the same gains would add 45.0 to 67.5: there `mix` is the cheaper. On
Hexagon the `mix` adds 55.8 packets, half again of the taps, against 13.0 to 16.1 for a sum
inside; on the M4 without an FPU the two are the same, about half again. The mix after and the
sum inside print one checksum on every key. H5's reasons besides cost are that one stage ramps
and saturates by pinned rules, and that fixed point then composes.

### 4.9 What it costs in memory

With the taps as channels the joint between the multitap and `mix` is a chain's workspace, and
`mix`'s ramp holds three matrices in its state; a sum inside would have neither (the audit's
finding 22). At a chunk of 64, in `float` (`measure 1`):

| | The chain's workspace | `mix`'s state | `mix`'s design |
|---|---:|---:|---:|
| 1 channel in, 8 taps, `mix<float, 8, 2>` | 2,308 bytes | 196 | 68 |
| 1 channel in, 16 taps | 4,356 | 388 | 132 |
| 1 channel in, 62 taps | 16,132 | 1,492 | 500 |
| 2 channels in, 8 taps, `mix<float, 16, 2>` | 4,612 | 388 | 132 |
| 2 channels in, 16 taps | 8,708 | 772 | 260 |
| 2 channels in, 31 taps | 16,388 | 1,492 | 500 |

The line is the other side. Eight Hermite taps of one channel and a longest time of 9,600 frames
are one line of 9,666 values; eight `delay_line` are eight lines of 9,603, eight times the
memory.

## 5. Fixed point

q15, q31 and Q4.27 are the last part, and a model comes before it (H17): a model of the
fixed-point multitap, written from this section, and the maintainer's reading of what it
measures, as `delay_line`'s and `feedback_delay`'s fixed point each had.

What the model is written from:

- A tap at rest is `delay_line`'s fixed-point read: weights in Q1.30 that sum to 1 exactly, the
  products summed exactly in an `int64`, rounded once, half up, and saturated
  (CAT-DELAY-LINE-024, 025, 027 and 028; 026 is the fade's, which the multitap does not use). A
  tap's read saturates there. With the taps as channels there is no sum of taps inside the
  stage, so there is no other place a value saturates; `mix` sums them by its own rules.
- A tap's glide is `feedback_delay`'s in fixed point: the read point Q32.32, its speed one
  `int64` of 32 + sigma bits of fraction, sigma from the glide's length, its weights made in
  integers each frame, its step saturating.
- **Each tap keeps its own sigma** with its two words (H10). A tap whose time is not new is not
  touched by a design, so its speed's scale does not move. A tap given a new time in the middle
  of its glide takes the design's words and sigma, and its speed is taken to the new scale,
  shifted by the difference of the two sigmas, toward zero where it narrows and saturated where
  it widens, as the library's `feedback_delay` does since `9f0203a` (H11; the audit's finding
  3). That is the one point where the multitap's fixed point is not the two stages' composed
  with nothing between.
- **Its longest time** is 2^31 - 1 less the read's `before`, as in `float` (H13).
- A spec's fraction counts 2^-32 frames, and the designer works in integers alone. The glide's
  words are 12 bytes, so a design holds 61 taps (section 4.2).

What the model is asked: the glide's arithmetic read a chunk at a time against frame by frame,
bit for bit; a tap's state in bytes; the floor of a tap at rest and gliding against `double`;
and the corner of section 4.4 across sigmas, both ways. The audit's arithmetic reviewer composed
one fixed-point tap from the line's read, `delay_weights` and `feedback_delay`'s step, and it
was each stage bit for bit, at rest and gliding; that program does not survive, and the model
repeats it.

### 5.1 What the model measured, and what the maintainer chose

The model was `docs/sketches/multitap_fixed/`, removed with the fourth pull request, as it said it
would be; commit `5d14a8e` is the last that holds it (throwaway evidence: a model in Python integers
written from this section, the same arithmetic composed from the library's own headers, and the
programs that hold one to the other; it was reviewed, and its `README.md` says what the review
found). Every number here is in its `out/`, written by its `measure.sh` and, for the keys,
`keys.sh`, on the tree at commit `cdc5837`, the last before the held step reached the library: on
a later tree its patch of the step does not apply, the step being the library's.

- **The two orders are the same bits**, so section 11's stop does not arise: 168 pairs of
  scenarios, 2,176,192 values a side, frame by frame against tap by tap a chunk at a time, 0
  differ, and 0 differ from the same reads with no ring (`out/model_orders.txt`). Which order
  each read runs is chosen on the pull request's count (section 9, item 13).
- **A tap at rest is `delay_line`'s read**, bit for bit against the library's stage, and **a
  gliding tap's point is `feedback_delay`'s** on every frame, against the library's stage,
  wherever that stage's step is defined (`out/agreement.txt`, parts 7 and 8).
- **Where it is not defined.** `detail::glide_step_fixed` adds the step to the point, and
  `feedback_delay` subtracts the goal from it, in int64 with no hold. A chain of designs of
  rising sigma, each taken up while the speed is high, carries the point past the word: in
  `feedback_delay` itself 11 designs over 761 frames on a line of 20,000 frames, where the
  undefined-behaviour sanitizer stops the library's stage at `glide.h:204:26`
  (`out/model_search.txt`, `out/agreement.txt` part 7). Drawn at random it is rare inside
  `feedback_delay`'s longest time, 0 of 3,000 cases, and 58 of 3,000 at the multitap's. The
  step is held (H19, H20): the point to its word, the error to int64, the new speed to 2^61.
  With the hold the stage runs those chains with no report, and no bit moves where the step was
  defined: `feedback_delay`'s battery and the multitap's pass over it. In the ratchet's build
  it moves `feedback_delay`'s two rows that glide in fixed point by 6.67 % and 6.76 % on the
  host, by 3.33 % and 3.79 % on Hexagon, and by -7.72 to -12.11 % on the four Cortex-M keys
  with this machine's toolchains (`out/cost.txt`, `out/keys.txt`); they are recorded again from
  that pull request's Bench run.
- **A glide that never ended** (H26). This bullet's numbers are not the model's: each is the
  library's battery's on the tree that holds the mend, printed or pinned by the test its filter
  names. From rest a time e away gives v' = -round(a round(a 2^sigma e)), which is 0 where e is
  under about 0.5 / (a^2 2^sigma); where e is also 2^-20 frames or more, 4,096 units of 2^-32
  frames, the end's test fails too, and the step gave back the state it was given: the stage
  glided for ever, its point standing. The finding is a second model's, of the same day, kept at
  `eff3543` on the branch `claude/hopeful-galileo-2jvhh2`, which is not merged; nothing here
  rests on it. Such a band is at
  glides of 13,593 to 16,383 frames and of 19,222 and more, and at no other; it reaches 12,765
  units at a glide of 48,000 frames and 6,091,433, 1.42e-3 frames, at 2^24 - 1, the farthest of
  any
  (`catenae_tests_feedback_delay --gtest_filter='feedback_delay_fixed_step.*'`, whose
  `ABandIsAtGlidesOf13593To16383AndFrom19222Frames` steps every glide length). The step now
  makes a speed of 0 that would stay 0 short of the time one unit toward it, and changes
  nowhere else: of 4,368 steps over sixteen glides, at the end's threshold and each band's
  edges, it acts on 60, and every step is the battery's model's (the same filter's
  `ASpeedOfZeroThatWouldStayZeroIsOneUnitTowardTheTime`). A glide of 48,000 frames from rest
  to a time 4,096 or 12,765 units away, either way, ends on frames 3 and 8,672, and one of
  2^24 - 1 frames from its band's edge on frame 6,087,340; a glide of 48,000 frames over one
  frame, which rests on frame 112,043, given, 10, 1,000 or 3,000 frames before that, a time
  4,096 units behind its point, ends 16,989, 16,709 and 15,067 frames later, at most 12,760
  units past that time
  (`--gtest_filter='*AGlideFromWithinTheBandCrawlsToItsTime:feedback_delay_fixed_crawl.*'`). The
  mend apart, a long glide ends in a crawl in every format, the point's step rounding a small
  speed away from zero; in fixed point the speed also stands where the step's change of it
  rounds to 0, above `double`'s nearing its time and below what `double`'s rises to on leaving
  rest toward a time very near. So E27's 0.7 % is of the glides and jumps it was measured at,
  and past them the frame of rest parts from `double`'s either way: a glide of 480,000 frames
  over one frame rests on frame 960,448 against `double`'s 987,974, 2.786 % sooner and at most
  7.36e-6 frames apart; one of 2^24 frames from 4,800 to 9,600, its points read every 64
  frames, on 47,526,976 against 47,881,984, 0.741 % sooner and 1.07e-4 frames apart, and one of
  2^24 - 1 frames on 46,907,648, 2.035 % sooner and 2.28e-4 frames apart; and one of 48,000
  frames over 28,772 units on frame 24,679 against 16,170, 52.6 % later
  (`--gtest_filter='feedback_delay_fixed_limits.ALongGlidePartsFromDoubles'`,
  CAT-FEEDBACK-DELAY-037, four measured glides and no bound). The fourth part's limit on a
  gliding tap (H25) is of the point's distance, not of the frame it rests on. The mend adds a
  test to every gliding frame and moves the code beside it, so the two rows that glide in fixed
  point and the probe set `feedback_delay_fixed` are taken once more, on every key, from the
  Bench run that counted it in the hold's pull request, 51403090592 (`bench/README.md`).
- **The held error is one-sided** (H21). A goal is a time and not negative, so the error leaves
  int64 only where the point is more than 2^31 frames under its goal, and there it is taken as
  2^31 frames under: from the word's least the fixed tap is pulled by half of what `double`'s
  is, and is within 1 % of its jump 15.9 to 16.9 % later (`out/model_corner.txt`). A point is
  under 0 frames only in the corner of section 4.4.
- **A tap's state** is 56, 56 and 64 bytes with a truncated, linear and Hermite read, against
  48, 48 and 56 in `float`; a design of 61 taps is 508 bytes and one of 62 does not compile
  (`out/model_state.txt`, `out/compose_sizes.txt`).
- **The floor at rest** is `delay_line`'s, the tap being its read (H24). Over noise at 200 drawn
  fractions it measures 0.5000, 5.9456 and 0.8050 of the last bit in q15, q31 and Q4.27 with a
  Hermite read; an input
  found by search reaches 0.500105, 7.5126 and 0.9383 through the library's own `delay_line`,
  past the 0.5001 and 6 that stage's requirement then stated (`out/model_floor_rest.txt`,
  `out/compose_worst.txt`); CAT-DELAY-LINE-027 now states bounds for any input (Q4.27's to 1.0),
  0.5002, 8.5 and 1 at rest, over every fraction. The multitap pins the parity and states no floor of its own.
- **A gliding tap against `double`** (H25). Over glides of 1 to 4,800 frames and jumps to 4,800
  the two points are within 9.61e-07 frames. Over glides of 1 to 48,000 frames a distance past
  2e-6 frames is at most 0.4201 of the jump times 2^-32, which is 0.21 frames at the multitap's
  longest jump, the glide's word being a mantissa of 32 bits, and one under it at most 1.364e-06
  frames (`out/model_floor_glide.txt`). A longer glide passes both: 1,048,576 frames over a jump
  of 1,000 reaches 6.594e-06 frames, a term the jump does not carry, which the fourth part
  measures across the glide's lengths before it states the limit.
- **The corner across widening sigmas** (H23). A glide of 4,800 frames given one of 480,000
  some frames in comes to rest 1.32 % sooner than `double`'s (1,893,809 frames against
  1,919,051), and a glide of 1 frame given one of 1,048,576, whose speed is held to 2^61 where
  the design is taken up, 4.83 % sooner: the fixed tap turns at 476,046,615 frames where
  `double`'s is held at the point's word, and rests after 5,468,697 frames against 5,746,115
  (`out/model_corner.txt`). Both are past E27's 0.7 %, which was measured on single glides.

### 5.2 What was built

The fourth pull request builds it by this section and H19 to H26, in `catenae/multitap.h`: the
stage's fixed tap is composed from the library's read and glide, and its battery
(`tests/test_multitap_fixed.cpp`) holds it bit for bit to a model written again from the
requirements, over the whole input and no ring, whose glide is the feedback delay's battery's.

- **Each tap** holds the 12 bytes of its glide's words and its speed in an `int64`; a new time takes
  the speed to the new scale before the words (H10, H11). A tap takes a glide's length only with a
  new time, so a length that changes every few frames does not restart it.
- **The order** in fixed point is frame by frame, Hermite's too, where `float` and `double` read
  Hermite tap by tap. Counted in the ratchet's build with this machine's toolchains, frame by frame
  over tap by tap is -5.13, -7.03 and -3.71 % for `multitap_hermite_q31` on the M4F, the M33 and the
  M55 and -2.93 % on Hexagon, +0.82 % on the host; gliding -1.62, -2.41, -3.04, -10.72 and -0.58 %;
  and q15 at rest -2.58, -0.42, -1.13, +3.52 and +10.34 %. A linear read is cheaper frame by frame
  as in `float` (`multitap_linear_q31` tap by tap is +12.5 to +23.2 %), and a truncated one is read
  so too, not counted here. Every row
  prints one checksum in both orders on every key.
- **The limit of a gliding tap** (H25). Its point is within 2e-6 + G 2^-33 + J 2^-32 frames of
  `double`'s, G the glide's length and J its jump, the term in G being the longer glide's that the
  model left to this part. A search of 1,009,816 drawn glides and directed ones around its worst
  found 0.6176 of that, at a glide of 9 frames over the longest jump, 0.3088 frames, which the
  battery pins with a sweep of the lengths (CAT-MULTITAP-022). Beside it the output's floor against
  the `double` read at the fixed tap's own point.
- **The held error and the corner** are CAT-MULTITAP-023 and 024, on the model's rows (H21, H23).
- **What `float` pays.** Its rows count as they were recorded, within 0.14 % on every key with this
  machine's toolchains. The two words of its glide are written a member at a time: copied as the
  struct the fixed point's are, they cost `multitap_truncated_f32` 8 % on the M4F and the M33.

## 6. The harness, the C ABI and the pages

### 6.1 The batteries

- The line: `tests/test_line.cpp`, in `catenae_tests_delay_line`: every read against a model
  over the whole input with no ring, in each format, counted from every frame of the line and
  not from two; the wrap at every position of a short line; `line_frames_for`, the least and the
  most against the reads' own extremes, and near 2^32; a line not pushed read again; the forward
  recipe at both its cases; the audit level's checks, each trapped. Its requirements are
  `requirements/line.sdoc`. The weights' requirements, CAT-DELAY-LINE-003 to 005 and 025 with
  their limits, stay `delay_line`'s, their numbers kept, and `test_line.cpp` cites them too.
- The two stages: their own batteries, unchanged, and their pins unchanged.
- The multitap: an image of its own, `catenae_tests_multitap`: the generic harness with its
  backing; each tap at rest against `delay_line`, bit for bit, at the times both designers
  accept; a gliding tap's read point against `feedback_delay`'s after every call, and its output
  against that stage's where the point is at or above its least time and against a model of the
  weights elsewhere (section 4.4); the two orders against each other; taps gliding together and
  crossing, each on its own length; a design set in the middle of a glide, with the corner's
  numbers; a design whose longest is not the one bound; the point's word under the sanitizer;
  the tail, a value not finite, the held read; its limits measured. Its requirements are
  `requirements/multitap.sdoc`.
- Compile-fail cases, the multitap's own alone: a design past 512 bytes, in `float`, `double` and
  q31, each of which expects the multitap's message; `Taps` of 0; a `Chunk` of 0; a format the
  stage has not. The holders that refuse a backing are a fixture's cases already and are not
  repeated (note 44).
- The line's example's battery (section 6.3) goes in `catenae_tests_delay_line` and not in the
  main image, which has passed the M55's 2 MB of code once.

### 6.2 The ratchet, the probes and the link gate

The two stages' rows and probes stay and are gated as they are; what the first pull request
records again is section 3.5's. The multitap gains rows at rest and gliding in each read in
`float`, a row that takes up new times every call, then rows in q31 and q15, and a
`callmax_design_multitap`; a probe set `multitap` with
`link_gate.MultitapImageHasNoSoftwareDouble`, and `multitap_fixed` with its own (H22). Their baselines and ceilings are copied from the
first Bench run that measures them.

### 6.3 The C ABI, the examples, the notebooks and the guide's pages

- For the line, a stage of the reader's own over it in `examples/`: a stage that freezes its
  line and reads it at a point that moves (`examples/freeze.h`), with its battery, a section of
  the C ABI (`capi/freeze.cpp`, its rows `freeze_*`: the C ABI's `line_truncated`, `line_linear`
  and `line_hermite` are the delay line's already), a notebook, and a page of the guide after
  Writing a controlled stage, which shows the hold of section 3.4 and says what section 3.6
  found of a kernel's copy.
- For the multitap, `examples/` gains a pattern of taps panned across two channels,
  `multitap | mix`, whose times a host moves between calls and whose pan a host moves along the
  equal-power path (`examples/multitap_pattern.h`); the C ABI a section of rows of the ninth
  kind, a chain that holds a backing (`capi/multitap.cpp`); a notebook that measures each tap
  against its time, draws a glide's pitch beside a linear ramp's, and measures `mix`'s dip and
  the host's remedy; and a page of the guide after A tape-loop echo.
- Each page is written by an agent on the Fable model, with the compiled example and the
  contract pages (D53), in the change that brings its code.

### 6.4 The files the work touches besides

The audit's finding 34 listed what sections 6, 7 and 10 had left out. With the first pull
request: `docs/contracts/outside.md` and `requirements/outside.sdoc`, which say the outside
project has one stage; `docs/assumptions.md`, for section 3.4's promise; `bench/README.md` and
`bench/ceilings.json`, for what is recorded again; `tests/CMakeLists.txt`; the umbrella;
`wscript`. With the second: `bench/CMakeLists.txt`, `bench/baselines.json`,
`bench/ceilings.json` and `scripts/ceilings.py` for the probe set; `tests/CMakeLists.txt`; the
umbrella for `multitap.h`; `wscript`. With the third: `capi/exports.txt`, the manifest,
`notebooks/catenae_py.py`, `examples/CMakeLists.txt`, `guide/src/SUMMARY.md`. `NOTICE.md` gains
nothing: no code is carried.

## 7. What this decision rewords

- `PLAN.md` gains the decision's row, numbered when it lands (D71 is the cancellers'), and
  its milestone's row, CH (H8), and section 13 loses nothing: no open question there names a
  multitap.
- `docs/contracts/glossary.md`, from the file as it stands (the audit's finding 33):
  - *tap* has a row, the stage that holds an analyzer, with a filter's taps, its coefficients,
    beside it. It gains a third sense: one read of a line among several, in a multitap.
  - there is no *line* row. One is added: the frames a stage keeps on a backing, the newest
    written over the oldest; `line<S, Ch>` is the type that views one; `delay_line` is a stage
    that reads one.
  - *chunk* has two senses, a chain's and a holder's. It gains a third: the frames a multitap
    writes before its taps read them.
  - *read* and *glide* gain the multitap beside the stages they name; *glide*'s "of a feedback
    delay" becomes "of a feedback delay's read point or a multitap's tap".
  - One number has three words today: "reach" on `delay_line`'s card, which is `before + 1`;
    `feedback_delay_design::span`, which is `before`; and now `delay_read_before`. The two
    cards say `delay_read_before<Read>` where they said reach and span.
    `feedback_delay_design`'s public `span`, `least_frames` and `most_frames` stay, defined by
    the line's numbers (section 9, item 10).
- The document, its sketch and the stage speak of taps beside `catenae/tap.h`,
  `requirements/tap.sdoc` and CAT-TAP-nnn, which are the analyzers' holder's. Nothing collides:
  the stage is `multitap`, its requirements `CAT-MULTITAP-nnn`, and the design's file keeps its
  name.
- `docs/contracts/stage.md`'s section on a backing gains the line as the way a stage keeps one.
- `delay_line.h`'s and `feedback_delay.h`'s cards keep every row; their `State` rows name the
  line.
- `CLAUDE.md` gains the milestone's paragraph as its parts land.

## 8. The questions the first draft asked, answered

The first draft asked four questions. The maintainer answered them on 2026-12-18, each as
recommended; none is open. The audit's nine choices, answered the same day, are H9 to H17.

1. **What a frame of the multitap's output is.** The taps as channels, `Taps x Ch` of them, and
   `mix` after it for each tap's gain and pan (H5). It was answered on a cost counted with
   contraction off, which is not the ratchet's build, and before the audit found that `mix` is
   not tap.multitap~'s pan and that the joint is workspace. The maintainer was asked again with
   those (Q1), and H5 stands (H9); section 4.7, 4.8 and 4.9 state the three.
2. **The line's name.** `line<S, Ch>`, in `catenae/line.h` (H6): it is the word the cards
   already use for it. A state's member spelled `line` beside it does not compile under GCC
   unless the type is qualified or reached through an alias, and both stages use the alias
   (section 3.7). The others were `tape`, `ring` and `line_view`.
3. **The latency the multitap reports.** 0, its card saying that each tap is late by its own
   time (H7). The other was the least tap's time.
4. **The milestone, and where it stands.** A milestone of its own, CH, before C9 (H8), since
   the line is public surface the freeze would otherwise have to leave out; its first pull
   request as soon as pull request 146 has merged, CN's pages going on beside it.

## 9. What this revision decides that no answer covers

The maintainer kept each as written on 2026-12-19 (H18). Items 1 to 4 and 6 to 7 stood in the
first draft; the rest are this revision's.

1. A read's time is counted from a frame the stage names, so one read serves a stage that
   writes first, one that reads first and one that reads a chunk behind (section 3.3).
2. The design holds each tap's time and not its weights (section 4.2).
3. A design has no count of taps in use: every tap is read every frame. tap.multitap~ sets its
   count at run time.
4. With the taps as channels, a frame is tap by tap: channel `t Ch + c`.
5. `multitap_spec<S, Taps>` has the three members of section 4.2 and a `with_<member>()` for
   each. It has no setter for one tap by its index; a tap is set by assigning `spec.taps[t]`.
   The other way is a fourth setter, `with_tap(t, time)`.
6. The glide moves to `detail`, shared by the two stages, and is not made public: an author
   outside who wants it asks for it.
7. The line has a guide page and an example of its own, and the multitap a second (section
   6.3); their names there, `freeze` and `multitap_pattern`, are this revision's.
8. The multitap declares `has_exact_latency` false and publishes no deviation; its card states
   the read's (section 4.5).
9. The public names of sections 3.2 and 3.8, among them the four that are new in this revision:
   `delay_read_longest`, `line_frames_for`, `line_least_frames` and `line_most_frames`, the last
   three free functions and not members, and their argument's name and sense, `ahead`. The line
   has `before(index)` and no member that steps by k frames or wraps a signed index, which every
   CatTools stage on a backing writes by hand (the audit's note 42): a stage steps with `after`
   and `before`, or keeps its own modulo.
10. `feedback_delay_design`'s `span`, `least_frames` and `most_frames` stay public, defined by
    the line's numbers, and the cards' "reach" and "span" become `delay_read_before<Read>`.
11. `catenae/stage.h` does not bring `catenae/line.h`: a stage that keeps a line includes it,
    and the umbrella names it.
12. The line's audit checks use `check::index_out_of_range`; no code is added, so no contract
    header changes for them. No member commits `write` (section 3.2).
13. The card says a kernel may work on a copy of the line and why; the two stages read through
    their state, as counted. Which copy the multitap's tap-by-tap kernel reads through is not
    contract and is chosen on its pull request's count (section 3.6).
14. What the first pull request records again, if the maintainer takes the patch's form: on
    Hexagon the three rows that fall past the gate; `stack.reset` for the three probe sets on
    the four Cortex-M keys, and `delay_line`'s `code.reset` on the two M4 keys (section 3.5).
    And Hexagon's `delay_line_truncated_f32`, which rises 5.79 %: the first pull request tries
    to bring it back, and if it cannot, the count goes to the maintainer before it lands
    (section 11).
15. The weights' requirements stay `delay_line`'s and are cited from the line's battery too
    (section 6.1).
16. The multitap's compile-fail cases are its own alone, and the line example's battery is in
    `catenae_tests_delay_line` (section 6.1).

## 10. Pull requests

Before the first, and not CH's: the read point's saturation in the library's `feedback_delay`,
in a pull request of its own after 146 merges (H12): pull request 152.

1. **The line.** `catenae/line.h`: the type, the read's numbers, the three functions and
   `delay_weights`, with `delay_read` and `delay_line_read` moved to it; `delay_line` and
   `feedback_delay` over it, no pin moving, in the form this design counts; its requirements
   and battery; the outside project's second stage; the contract page's section, the
   assumption, the glossary's rows and the umbrella; the rows and ceilings of section 9's item
   14 recorded again from its Bench run.
2. **The multitap in `float` and `double`.** The glide in a header and a unit of its own,
   `feedback_delay` over it with no bit moving, which is the part not prototyped; the stage and
   its designer, its battery in an image of its own, its requirements, the ratchet's rows, the
   probe and the link gate.
3. **The pages.** The two examples, the C ABI's sections, the notebooks and the guide's pages.
4. **Fixed point**, after its model and the maintainer's reading of it (H17): q15, q31 and
   Q4.27, by section 5. Ahead of it, and not CH's, the fixed-point glide step is held in a
   pull request of its own (H19, H20, and with it H26's mend), as 152 was ahead of
   the first.

## 11. What would stop the work

- If, on a key CI gates, a ratchet row of either stage rises past 3 % of its baseline over the
  line and cannot be brought back with no bit moving, the counts go to the maintainer before the
  first pull request lands: the row is recorded again with its reason, or that stage keeps its
  own read. One row does in the sketch, Hexagon's `delay_line_truncated_f32`, by 5.79 %. A row
  that falls past 3 % is recorded again, as the gate asks: three do, on Hexagon.
- If a probe's figure passes its ceiling over the line and cannot be brought back, it is
  recorded again with its reason in the same pull request, as the ceilings ask. The reset's
  stack does on the four Cortex-M keys, by 8 bytes, and two other orders of the reset did not
  bring it back (section 3.5).
- The second pull request has the same two stops for `feedback_delay`'s rows, probes and
  state's size over the shared glide, which is not prototyped.
- If a tap at rest is not `delay_line`'s read bit for bit at a time both designers accept, or a
  gliding tap's read point not `feedback_delay`'s, once the glide is shared, the work stops and
  reports it. The sketch holds both for a tap's bits; the sharing it does not have.
- If the fixed-point model finds that a tap read a chunk at a time is not the tap read frame by
  frame, bit for bit, the fourth pull request waits on the maintainer. It found them the same
  (section 5.1).
- If a multitap pattern is found claimed by a patent in force, the stage waits on the
  maintainer. None is known: a tapped delay line is in print from 1979, and the one patent
  found names a crossfader and has ended. No search for a multitap whose taps glide has been
  made.

## 12. What this design has not done

- The sketch's multitap is called directly. It is not a stage through the library's chain: its
  ports, its traits, its backing at the chain's reset and its place in a holder are designed
  from `delay_line`'s and not prototyped. The chain's workspace of section 4.9 is measured with
  a stage of the multitap's channel counts in its place, a `mix` of `Ch` to `Taps x Ch`.
- The glide is not shared: the sketch copies the step and calls `detail`'s designer.
  `feedback_delay` over a shared glide is not built or counted.
- Fixed point is not sketched for the multitap. Its model is section 5's, and what was built of it
  section 5.2.
- The outside project's stage over the line is not written here; the audit's reviewer wrote one
  over the audited surface, and it does not survive.
- The kernel's copy is measured in `float` only; where a store may alias the line's words, in
  q31 and Q4.27, is the audit's reading of the M4F's code and is not counted.
- MSVC and AppleClang have not built the patch; nor has a 32-bit host run the line's index
  arithmetic outside QEMU.
- The patched rows are counted at C++17 only; the C ABI's battery, the examples' tests and the
  notebooks have not run over the patch.
- TapTools' ramp beside the glide, the host's remedy for `mix`'s dip, the clamp's cost and the
  port of `scrub.h` are the audit's reviewers', whose programs do not survive; each is quoted
  as the audit's and measured again where it lands.
- No patent search for a multitap whose taps glide.
- A design whose times are held by `table_view`, for more taps than 512 bytes hold, as `mix`'s
  matrix is.
- A tap's time at signal rate; a gain or a filter inside a tap; a count of taps in use; a pan
  stage.
