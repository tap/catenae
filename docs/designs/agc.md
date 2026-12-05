# `agc`: the design

<!-- Copyright 2026 Timothy Place -->

The working design of `agc<S, Ch, Weighting>` (PLAN.md D56 and section 3.5), in enough detail
to build from. It is a document with a short life: when the stage lands, its card, its
requirements (`requirements/agc.sdoc`) and its guide page are the record, and this file is
removed in the pull request that completes them.

## 1. Where it stands

| | |
|---|---|
| Accepted by the maintainer (2026-12-05) | The shape: one gain for all channels, the level a mean square, the powers of the channels added, a gain that holds below a gate. `Weighting` as a stage type. The charter's "dynamics without a side chain" read as allowing a filter inside the detector. Mean square only, no peak detector. The name `agc`. And O1 as proposed: ITU-T G.169's clauses cited for what the stage does, the mechanism the stage's own. |
| Open, his to decide | Whether the compressor paper's equations, now read, are cited for the mean and the smoothing (section 12, O2). |
| Open, found while designing | A hold time before the gain rises (O3). Where the gain rests (O4). The detector's format in q15 (O5). |
| Audited | 2026-12-05, at `59049b4`: `docs/audits/2026-12-05-agc-design.md`, 38 findings, 12 of them major. This document is as it was audited and is not yet changed for them: its sections 2, 4, 8 to 11 and O1 are not to be built from until the maintainer has decided what follows. |
| Built | Nothing. |

## 2. What it is, and what it is not

A leveler. It measures the level of its input, slowly, and moves one gain so that the level
settles at a target. Two uses shaped it:

- **A microphone.** A talker near or far, loud or quiet, at one level. The detector is
  high-passed so that rumble and handling do not set the gain, and the gain holds in a pause
  so that the room's noise is not raised to the target.
- **A programme.** Speech, music and effects at one loudness. The detector is K-weighted and
  its channels weighed as ITU-R BS.1770-4 weighs them, so the target is in LKFS.

It is not a detector of speech: its hold is a test of level, and noise above the gate is
leveled as speech is. It is not a loudness normalizer: BS.1770's integrated loudness is a
gated mean over a whole programme and is applied as one gain, where this moves its gain
within the programme. It is not a limiter: it does not look ahead, and an onset passes at
the gain that was held before it.

## 3. The surface

```cpp
// catenae/agc_design.h

/// What an agc is designed from.
struct agc_spec {
    double target_db;          ///< the level the output settles at, dB
    double max_gain_db;        ///< the most it raises, 0 or above
    double min_gain_db;        ///< the most it lowers, 0 or below
    double gate_db;            ///< below this level the gain holds
    double integration_frames; ///< the level's time constant, frames
    double attack_frames;      ///< the gain's time constant when it falls, frames
    double release_frames;     ///< the gain's time constant when it rises, frames
    double reference_db;       ///< added to the level: 0, or -0.691 for a level in LKFS
    // a constexpr with_<member>() for each, by detail::with
};

template <typename T, std::size_t Ch>
struct agc_numbers;            // section 5

template <typename S, std::size_t Ch>
class agc_design {             // a class, made only by make() or from_table()
  public:
    using value_type   = detail::dynamics_value_t<S>;
    using numbers_type = agc_numbers<value_type, Ch>;
    using spec_type    = agc_spec;
    using weights_type = std::array<double, Ch>;

    static expected<agc_design, status> make(const agc_spec& spec) noexcept;   // every weight 1
    static expected<agc_design, status> make(const agc_spec& spec, const weights_type& weights) noexcept;
    static constexpr agc_design from_table(const numbers_type& numbers) noexcept;
    constexpr const numbers_type& numbers() const noexcept;
};
```

```cpp
// catenae/agc.h

/// No weighting: the level is the input's own, and no copy is made.
struct unweighted {};

template <typename S, std::size_t Ch, typename Weighting = unweighted, std::size_t Block = 64>
class agc {
  public:
    using input_port     = port<S, Ch>;
    using output_port    = port<S, Ch>;
    using design_type    = agc_design<S, Ch>;
    using weighting_type = Weighting;

    static constexpr bool is_in_place = true;
    struct state;      // section 6
    struct workspace;  // section 6; no_workspace when unweighted

    explicit constexpr agc(const design_type& design) noexcept;                    // unweighted only
    constexpr agc(const design_type& design, const Weighting& weighting) noexcept;

    static expected<agc, status> make(const agc_spec& spec) noexcept;                               // unweighted
    static expected<agc, status> make(const agc_spec& spec, const Weighting& weighting) noexcept;
    static expected<agc, status> make(const agc_spec& spec, const typename design_type::weights_type& weights,
                                      const Weighting& weighting) noexcept;

    constexpr const design_type& design() const noexcept;
    constexpr void set_design(const design_type& design) noexcept;   // between calls
    constexpr const Weighting& weighting() const noexcept;
    constexpr Weighting& weighting() noexcept;                       // to change between calls, as inject's generator()

    void reset(state& st) const noexcept;
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept;
};
```

The sample type is first and always written. `Weighting` and `Block` have
defaults because most uses name neither or only the first. There is no deduction guide.

As it is used:

```cpp
// A microphone at 48 kHz, one channel, a 100 Hz high-pass ahead of the detector.
using detector_hp = biquad<float, 1>;
const auto hp     = detector_hp::make(biquad_spec{/* a high-pass at 100 Hz */});
const auto level  = agc<float, 1, detector_hp>::make(
    agc_spec{}
        .with_target_db(-20.0)
        .with_max_gain_db(24.0)
        .with_min_gain_db(-12.0)
        .with_gate_db(-50.0)
        .with_integration_frames(2400.0)
        .with_attack_frames(4800.0)
        .with_release_frames(96000.0),
    *hp);

// A stereo programme at -23 LKFS.
const auto k       = k_weighting_design<float>::make(48000.0);       // a biquad_design<float, 2>
const auto leveled = agc<float, 2, biquad<float, 2, 2>>::make(
    agc_spec{}.with_target_db(-23.0).with_reference_db(-0.691) /* ... */, biquad<float, 2, 2>{*k});

auto strip = chain(*level) | limiter<float, 1, 48>{ceiling};         // a ceiling after it
```

The numbers in these two are illustrations for this document. The example that ships pins
its own, and the guide's page says where each came from.

## 4. The method, frame by frame

Levels are in nepers, the natural logarithm of an amplitude, as the other dynamics stages'
are (`dynamics_design.h`): the per-frame path takes one `log` and one `exp` in S. A mean
square m is in units of full scale squared; its level is half its logarithm.

For each frame, in this order, with `x` the input frame, `w` the weighted frame (section 6;
`x` itself when unweighted) and `n` the design's numbers:

```text
1.  p = sum over c of n.weights[c] * (w[c] * w[c])            the frame's power, accumulated in S, c ascending
2.  if p is finite:  m = n.mean * m + n.mean_complement * p   the mean square
                     if m < 2^-64:  m = 0                     rest: no subnormal is held
3.  M = max(m, 2^-64)                                         silence has a level, -192.7 dB
    if M >= n.gate:                                           the gate is a mean square
        L = 0.5 * log(M)                                      the level, nepers
        d = clamp(n.target - L, n.min_gain, n.max_gain)       the gain asked for
        if d < g:   g = n.attack  * g + n.attack_complement  * d
        else:       g = n.release * g + n.release_complement * d
        if |g| < 2^-64:  g = 0
4.  out[c] = x[c] * exp(g)   for each c
```

What each step fixes:

- **1.** The channels' powers add, each weighed, as BS.1770-4 equation 2 adds them: two equal
  channels read 3.01 dB above one. A caller who wants the mean of the channels gives each a
  weight of 1 / Ch.
- **2.** A one-pole mean of time constant `integration_frames`, the compressor paper's RMS
  detector (its equation 10; section 12, O2): `n.mean` is exp(-1 / tau), the paper's alpha
  with tau in frames, the time to 1 - 1/e of a step, and its complement -expm1(-1 / tau),
  made in double, as every time constant of the family is.
  A frame whose power is a NaN or infinite is not read, and the mean holds. Below 2^-64
  (-192.7 dB, the family's floor squared, `k_dynamics_rest`) the mean is 0: after silence it
  reaches rest exactly, in finite time, whatever the host flushes.
- **3.** The gate is compared as a mean square, so a frame below it takes no `log`. The
  reference is taken off the target and the gate when the design is made, so the per-frame
  path does not carry it: `n.target` is (target_db - reference_db) in nepers, `n.gate` is
  10^((gate_db - reference_db) / 10). Below the gate nothing is written to `g`: the gain is
  held bit for bit, and the mean goes on being measured, which is how the hold ends. The
  smoothing is the paper's smooth branching form (its equation 16) on the gain, in the log
  domain and after the gain computer, where the paper puts its detector. `tau = 0` makes a
  coefficient 0 and its complement 1, so that smoothing is instant. A step of the gain is
  at most the complement times the distance between the limits, which bounds how fast it
  rises: (max_gain_db - min_gain_db) / release_frames dB a frame, to first order.
- **4.** One gain for every channel. At `g = 0` the gain is `exp(0)`, exactly 1, and the
  output is the input bit for bit.

The gain asked for, d, is the line of slope -1 through the target, stopped at the two
limits. Settled on a signal of steady power at or above the gate, g is d, and the output's
level by the same measure is the target, or the input's level moved by a limit.

Two smoothers stand in series, the mean and the gain, so the time the output takes to
answer a step is not either time constant alone. The card states both and the battery
measures the step: the frames to within 1 dB of the settled gain, for the example's
numbers, up and down.

What a steady tone does: the mean of a sine's square ripples at twice its frequency, and
because the gain's two directions differ the ripple biases the settled gain toward the
faster one. The bias is measured and stated on the card as a bound over tones from 50 Hz at
the example's times; it falls as the integration time grows. A signal of constant power (a
square wave, DC) has none, and pins the static line exactly.

## 5. The design

```cpp
/// An agc's numbers, in nepers, mean squares and one-pole coefficients.
template <typename T, std::size_t Ch>
struct agc_numbers {
    T                 target;             ///< the target less the reference, nepers
    T                 gate;               ///< the gate less the reference, as a mean square
    T                 max_gain;           ///< nepers, 0 or above
    T                 min_gain;           ///< nepers, 0 or below
    T                 mean;               ///< exp(-1 / tau), the level's
    T                 mean_complement;    ///< 1 - it, made as -expm1(-1 / tau)
    T                 attack;             ///< the falling gain's coefficient
    T                 attack_complement;  ///< 1 - it
    T                 release;            ///< the rising gain's coefficient
    T                 release_complement; ///< 1 - it
    std::array<T, Ch> weights;            ///< each channel's weight in the sum
};
```

In float with two channels that is 48 bytes; the stage's configuration is it and the
weighting's.

The designer is compiled, in double, beside its siblings in `src/dynamics_design.cpp`, where
the one-pole and the level checks it shares already are:
`detail::agc_scalars_of(const agc_spec&)` returns the ten scalars or a status, and the
header's `make()` rounds them and the weights to S and checks what rounding can break, as
`detail::dynamics_design::make()` does. The channel count stays out of the compiled code.

`make()` returns:

| Status | For |
|---|---|
| `invalid_argument` | a NaN anywhere; an infinite target, gate, reference or gain limit; `max_gain_db` below 0 or `min_gain_db` above 0; a time that is negative or infinite; a weight that is negative or not finite; every weight 0 |
| `out_of_range` | target less reference, gate less reference, or a gain limit beyond 200 dB in magnitude; a time constant whose coefficient rounds to 1 in S |
| `out_of_range`, fixed point only | `max_gain_db` of 4 bits (+24.08 dB) or more, which Q4.27 cannot apply; a weight of 4 or more (section 8) |

A gate below -192.7 dB is no gate: silence is read at that level, the family's floor, so
nothing is below it, and in silence such a design's gain rises to its limit.
`from_table(numbers)` checks the same ranges in S and reaches `check::table_rejected`, or
does not initialise a constant, as the family's do.

The gain limits straddle 0 dB because the gain rests at unity (O4): a design whose limits
exclude unity would start outside them.

## 6. The weighting

`Weighting` is `unweighted`, or a type that meets all of these, each a `static_assert`
with its own message and its own compile-fail case:

| Asked of it | Why |
|---|---|
| a stage: `stage_traits<Weighting>::opted_in` | it is run through the stage contract |
| its input and output ports are both `port<S, Ch>`, interleaved | it reads the input and writes the detector's copy |
| ratio 1:1 and frame-synchronous | every frame in has its weighted frame in the same call |

Nothing is asked of its latency or its tail. A recursive filter, whose latency is not exact
and which `parallel` therefore refuses, is as good here as any: its delay moves the level,
which is slow, and never the audio. It need not run in place, since it is run from the
input into the workspace and the input is never written before it is read.

```cpp
struct state {
    level_type mean;                                   ///< m
    level_type gain;                                   ///< g, nepers
    typename stage_traits<Weighting>::state weighting; ///< absent when unweighted
};

struct workspace {                                     ///< no_workspace when unweighted
    std::array<value_type, Block * Ch>          weighted; ///< the detector's copy of a block
    typename stage_traits<Weighting>::workspace inner;    ///< the weighting's own
};
```

`run` takes a call in pieces of at most `Block` frames, as `inject` and `planar_section`
do: the weighting is run over the piece from `in` into `ws.weighted`, then the frames of
the piece go through section 4. In place, `out` is `in`: the piece's weighted copy is
complete before any of its frames is written, so the weighting never reads a frame the gain
has touched. The output is the same bits for any `Block` and any chunking, because the
weighting's is (it is a stage) and section 4 is frame by frame.

`reset` zeroes the mean and the gain and brings the weighting's state to rest through
`stage_traits<Weighting>::reset`. The stage writes `reset` rather than declaring
`rests_at_zero`, because the weighting may not rest at zero. `holds_view<agc<...>>` is
`holds_view<Weighting>`, as `named` passes its stage's on. The stage does not derive from
`one_to_one_immediate` when it has a weighting, whose configuration is a member; whether
the unweighted one may is settled by the size the test pins, and it declares the members
itself if deriving costs a byte.

The two cases are two partial specialisations of one detail template
(`detail::agc_detector<S, Ch, Weighting, Block>`), so the unweighted stage carries no empty
member and no copy.

## 7. The contract's numbers

| Contract | |
|---|---|
| Ports | `port<S, Ch>` in and out |
| Ratio | 1:1, in place, input group 1 |
| Configured | an `agc_design<S, Ch>` and the weighting, by value; `set_design()` and `weighting()` between calls |
| State | the mean square, the gain, the weighting's state; at rest the mean 0 and the gain unity, by `reset` |
| Workspace | `Block` frames of the detector's copy and the weighting's own; none when unweighted |
| Latency | exactly 0: a frame's gain includes that frame's power |
| Tail | 0 frames: silence in is silence out. After silence the mean reaches 0 and the gain holds where it was |
| Formats | float and double; q15, q31 and Q4.27 in the third pull request |
| Contraction | pinned with it off, as the family is |
| Limits | section 9's four |

`set_design()` applies from the next call to the state as it stands. The limits bound where
the gain goes, not where it is: a gain outside a new design's limits moves inside them by
its attack or release once the level is at or above the gate, and until then holds.

## 8. Fixed point (the third pull request)

The same four steps in integers, with no FPU and no libm, on `detail/log_domain.h`. This
section fixes the formats; its arithmetic is new numeric design and is reviewed with its own
pull request.

- **Power.** Each sample squared exactly in 64 bits, shifted right so that `Ch` weighted
  squares fit 62 bits, the shift a constant of the type (the meters' rule, floor(log2) of
  what is summed). A weight is Q2.14 in an int32, below 4, which holds BS.1770's 1.41.
- **Mean.** A 64-bit value, each step `m += floor(c * (p - m) / 2^31)` with c the Q0.31
  complement, the 64 by 32 product taken in two halves. Floored, it never passes its target,
  reaches 0 exactly from above, and has no limit cycle.
- **Level.** log2 of the 64-bit mean: its leading zeros give the whole part, its top 32 bits
  go to `log2_q8_24`. Half of it, less the format's fraction bits, is the level in bits as
  Q8.24. The gate is compared as a 64-bit mean, so a gated frame takes no log.
- **Gain.** g in bits as Q8.24, each step `one_pole_step` (floored, toward its target and
  never past), then `exp2_q4_27(g)` and `apply_q4_27`, one rounding a sample, saturated. At
  g = 0 the output is the input bit for bit. A gain of 4 bits or more cannot be applied,
  so `make()` refuses `max_gain_db` from +24.08 dB.
- **The weighting** is a stage over `port<S, Ch>` in the same format, whose output saturates
  at full scale. K-weighting's shelf has 4 dB of gain, so a full-scale input rich above
  2 kHz is under-read by what saturates; and in q15 a `biquad<q15, Ch, 2>`'s noise at
  K-weighting's 38 Hz high-pass sets a floor under the level (O5). Both are measured and
  stated as limits.

In the first pull request a fixed-point `agc` meets the stage contract and does not run:
`tests/q31_traits.cpp` instantiates its contract, and a compile-fail case pins the message
of its `run`, as the dynamics stages did between C3 and C6.

## 9. The requirements, as drafted

`requirements/agc.sdoc`, in the form `gain` and `handoff` pilot: each a WHEN and a THEN,
cited by `// @relation(CAT-AGC-nnn, scope=function)`. The header's card is the new form's,
with no `Method` or `Rationale` row and no decision named by number.

| UID | Kind | WHEN | THEN |
|---|---|---|---|
| CAT-AGC-001 | Promise | From reset, in place or not, the input cut into calls of any sizes, at any `Block`. | Each frame is multiplied by exp(g), g from section 4's four steps in order; every channel takes the same gain; the output is the same bits however it is cut. |
| CAT-AGC-002 | Promise | A signal of steady power whose level L is at or above the gate has run until the gain is still. | The gain is clamp(target - L, min, max) within the bound the battery states: the output's level is the target where the limits allow it and the input's moved by a limit where they do not. |
| CAT-AGC-003 | Promise | The mean square is below the gate. | The gain is the last frame's, bit for bit, for as long as it stays below; it moves again from the first frame whose mean is at or above. |
| CAT-AGC-004 | Promise | The stage has a weighting. | The level is taken of the weighting's output over the input, the output a stage of that configuration writes from its own reset; the audio is the input times the gain, and the weighting's response is not in it. |
| CAT-AGC-005 | Promise | Silence follows any input. | The output is silence at once (latency 0, tail 0); the mean reaches exactly 0 in finite time; the gain is where the last frame at or above the gate left it. |
| CAT-AGC-006 | Promise | A design is set between calls. | It applies from the next call to the state as it stands; a gain outside the new limits moves inside them by its attack or release once the level is at or above the gate. |
| CAT-AGC-007 | Promise | The float stage and the double one read the same input. | Their gains agree within the bound the battery states. |
| CAT-AGC-008 | Promise | The weighting is the K-weighting sections, the weights BS.1770-4's and the reference -0.691 dB, over a steady programme at or above the gate. | The momentary loudness `loudness_meter` reads on the output is the target within the bound the battery states. |
| CAT-AGC-009 | Limit | A louder passage begins. | Its first frame is multiplied by the gain held before it: nothing looks ahead, and the output passes the target until the attack has acted. |
| CAT-AGC-010 | Limit | Noise of steady power at or above the gate, and no other signal. | It is raised to the target as any signal is: the gate tests level and nothing else. |
| CAT-AGC-011 | Limit | A frame holds a NaN or an infinity. | Its power is not read and the mean holds; each sample is still multiplied by the gain. With a weighting whose state a non-finite sample poisons, the level is not read again until reset. |
| CAT-AGC-012 | Promise | `Weighting` is not a stage, its ports are not `port<S, Ch>`, it is not 1:1 and frame-synchronous, or `Block` is 0. | The type does not compile, each with its own message. |
| CAT-AGC-013 | Promise | The gain rises. | Each frame's rise is at most the release's complement times (max_gain - min_gain): a caller bounds the rate in dB a second by the release it gives. |
| CAT-AGC-DESIGN-001 | Promise | `make()` is given a spec and weights within the card's ranges. | The numbers are section 5's, within rounding to S, the reference taken off the target and the gate. |
| CAT-AGC-DESIGN-002 | Promise | `make()` is given what section 5's table names. | It returns the status the table names, and accepts each bound. |
| CAT-AGC-DESIGN-003 | Promise | `from_table()` is given numbers. | A design's own are accepted bit for bit; numbers out of range do not initialise a constant, and at run time reach `check::table_rejected`. |

The fixed-point requirements (the integer equations, their bounds against the double stage,
the refused gains and weights) are written with the third pull request and take the next
numbers.

## 10. The battery

`tests/test_agc.cpp` and `tests/test_agc_design.cpp`, in `catenae_tests` beside the
dynamics', typed over `float` and `double`. The reference is a model written again in the
test from section 4, as `reference_compressor` is, not a call into the stage.

| Test | Pins |
|---|---|
| The stage is its card's equations: bursts at several levels, two channels, against the model bit for bit; in place the same bits; the harness's `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`, `chunking_is_bit_exact` | 001 |
| Any `Block` (1, 7, 64) with a `biquad` weighting gives the same bits | 001 |
| The static line: a square wave of constant power at levels from below the minimum gain's reach to above the maximum's; the settled gain against clamp(target - L, min, max) | 002 |
| A tone's bias: sines from 50 Hz at the example's times; the settled gain's departure from the line, the bound recorded | 002 |
| The step: frames to within 1 dB of the settled gain, a 20 dB step up and down, recorded | 002 |
| The gate: a level below it for a second after a settled passage, the gain's bits unchanged; then a level above it, and the gain moves on the first frame | 003 |
| G.169's noise test, in this stage's units: after a settled passage, 10 s of white noise below the gate; the gain is where it was (the Recommendation asks for within 1 dB; here the same bits) | 003 |
| The rate of rise: the largest step of the gain over a 40 dB fall in level, against the bound; and the release that keeps a 36 dB range under G.169's 10 dB a second | 013 |
| The weighting is the detector's alone: a high-pass weighting and a tone below its cutoff, the gain held, the output the input times that gain; and the gain against a model fed by a separate `biquad` stage's output, bit for bit | 004 |
| Silence: output zero at once; frames until the mean is exactly 0; the gain's bits unchanged after | 005 |
| A design set between calls, the state as it stands; narrowed limits, held while gated, then inside | 006 |
| Float against double over the bursts, the worst difference in the gain recorded | 007 |
| K-weighted, stereo, -23 LKFS: a 997 Hz tone and pink noise from `pink_noise`, the output's momentary loudness by `loudness_meter` | 008 |
| An onset's first frame times the held gain | 009 |
| White noise above the gate settles at the target | 010 |
| A NaN and an infinity in a frame: passed, the mean unchanged; with a `biquad` weighting, the gain held until reset | 011 |
| Sizes: the configuration, the state and the workspace, unweighted and with a two-section biquad | the card |
| `test_agc_design.cpp`: the numbers of a spec; each rejection and each bound; `from_table` | DESIGN-001 to 003 |
| `tests/test_designs.cpp`: `agc_spec`'s setters, and that it is an aggregate | CAT-STAGE-015 |

Compile-fail cases, each with its control in the ordinary build:
`agc_weighting_not_a_stage.cpp`, `agc_weighting_port.cpp` (a channel count and a format),
`agc_weighting_rate.cpp` (an `up2`), `agc_block_zero.cpp`, `agc_fixed_point_run.cpp`,
`agc_table_out_of_range.cpp`.

## 11. The work, in three pull requests

**First: the design and the stage in `float` and `double`.**

| File | What |
|---|---|
| `include/catenae/agc_design.h` | `agc_spec`, `agc_numbers`, `agc_design` |
| `src/dynamics_design.cpp` | `detail::agc_scalars_of` |
| `include/catenae/agc.h` | `unweighted`, `agc`, its card |
| `include/catenae/catenae.h` | the two headers (`scripts/check_umbrella.py`) |
| `requirements/agc.sdoc` | section 9 |
| `tests/test_agc.cpp`, `tests/test_agc_design.cpp`, `tests/test_designs.cpp`, `tests/q31_traits.cpp`, `tests/compile_fail/agc_*.cpp`, `tests/CMakeLists.txt`, `wscript` | section 10 |
| `docs/contracts/glossary.md` | rows for *weighting*, *gate* and *leveler*; the guide's Glossary page prints them |
| `docs/reference.md` | the two headers |
| `PLAN.md`, `CLAUDE.md` | what is done |

**Second: what a reader meets.**

| File | What |
|---|---|
| `examples/leveling.h`, `examples/leveling.cpp` | the microphone and the programme, each ahead of a `limiter`, their designs as tables |
| `guide/src/leveling.md`, `guide/src/SUMMARY.md` | the page, after Dynamics, written by a spawned agent from the example and the card |
| `capi/leveling.cpp`, `capi/catenae_manifest.h`, `capi/catenae_c.h`, `capi/exports.txt` | the C ABI's section |
| `notebooks/leveling.ipynb` | the notebook: the gain over a recorded level's steps, the hold in a pause, the K-weighted loudness before and after |
| `bench/icount/agc_main.cpp`, `bench/icount/dynamics_design_main.cpp`, `bench/CMakeLists.txt`, `bench/baselines.json`, `bench/README.md` | `agc_f32` (unweighted, two channels), `agc_k_f32` (K-weighted), `callmax_design_agc`, their numbers copied from the run that measured them |
| `docs/designs/agc.md` | removed, unless the third pull request still needs section 8 |

**Third: q15, q31 and Q4.27.** Section 8, its requirements and battery
(`tests/test_agc_fixed.cpp`), the example's strip in q31 from tables, `agc_q31` in the
ratchet and the probe set, and the guide's Fixed point page where it lists what runs in
integers.

Each ends with its battery green on every leg. The first is the only one the others wait
for.

## 12. Open decisions

What was read for this section was read by a search run for it on 2026-12-05, from the
copies section 13 links. The quotations are as that search reported them; each is checked
against its document before a card or a requirement quotes it.

**O1. The hold below a level, and the limits of the gain.** The library's rule is published
methods, cited. What the literature gives is a requirement for each and a method for
neither.

| Source, and how far it was read | What it gives |
|---|---|
| ITU-T G.169, "Automatic level control devices" (05/2011), pages 1 to 14 and 24 to 30 of 30 | It "does not define a standard algorithm". Clause 7.2: a design "may include a fixed or adaptive threshold level, below which a signal will not elicit a gain response". Clause 7.3: in pauses "there may be an undesirable tendency for the gain to adjust in response to the level of background noise", and a device "must incorporate measures to discriminate between the wanted signal and noise"; its test A puts in at least 10 s of white noise at -40 dBm0 and asks that the gain be "within 1 dB" of what it was. Clause 7.1.2: the maximum gain "should not exceed +15 dB" and the "gain should not increase at a rate of more than 10 dB/s". No minimum gain. |
| Archibald, TI application reports SPRAAL1 and SPRAAJ4 (2008), in full | A level threshold that classes a sub-frame as noise, and a maximum gain, 20 dB nominal. In noise their gain goes back toward 0 dB or to a set attenuation; it does not hold. |
| Moore, Trends in Amplification 12(2), 2008, pp. 103 to 112 | A slow AGC with a hold-off time in which the gain does not change when the level drops. A review; the papers it reports were not retrieved. |
| Giannoulis, Massberg and Reiss, in full | Nothing on a gate, a maximum gain or an AGC. A hold is named once and not defined. |
| ITU-R BS.1770 and EBU Tech 3341 | A gate on a level for the integrated measure only; momentary and short-term loudness are "not gated". A precedent, not this gate. |

So the hold below a threshold is what G.169's clause 7.2 names and its clause 7.3 asks
for, and a gain that holds passes test A where one that returns to 0 dB, as the TI reports'
does, passes it only by chance. The maximum gain is clause 7.1.2's, its +15 dB a telephone
network's number and not this stage's. The minimum gain has no source.

The choices:

- **(a) Cite the requirement, own the mechanism.** The card says the gate is the threshold
  of G.169 clause 7.2 and that the stage's answer to clause 7.3 is to write nothing to the
  gain below it; that the maximum gain is clause 7.1.2's kind of limit with the caller's
  number; and that the minimum gain is the stage's own. The battery carries test A and the
  rate of rise in the stage's own units (section 10). **Accepted, 2026-12-05.**
- **(b) Cite nothing**, and state all three as the stage's own numbers, as `pink_noise`
  does for its crest factor.
- **(c) A rate in dB a second in place of the release's time constant**, since that is the
  form G.169 states its limit in. It would make the rise linear in dB and leave the
  compressor paper's smoothing for the fall only. Not proposed: the family's times are all
  time constants, and requirement 013 gives the caller the bound.

The equations of sections 4 and 5 are the same under (a) and (b).

**O2. The compressor paper, for the mean and the smoothing.** Giannoulis, Massberg and
Reiss (JAES 60(6), 2012) was read in full, from the copy on its last author's own pages.
What section 4 takes from it:

| Here | In the paper |
|---|---|
| Step 2, the mean square | Equation 10 (section 2.3.1), the RMS detector: y²[n] = α y²[n-1] + (1 - α) x²[n]. Its block mean, equation 9, it calls "generally unsuitable for real-time implementations" for its latency. |
| A time constant | Equation 7, α = exp(-1 / (τ fs)), τ "the time it takes for this system to reach 1-1/e of its final value". |
| Step 3, the smoothing | Equation 16 (section 2.3.4), smooth branching: one coefficient when the value rises, the other when it falls, each a one-pole toward the input. The paper prefers its smooth decoupled form, equation 17, which `compressor` uses, and names smooth branching as the alternative. |
| Where the smoothing stands | Section 3.2: "the preferred position for the detector is within the log domain and after the gain computer". Step 3 smooths the gain asked for, in nepers. |
| Feed-forward, at a slope of -1 | Section 3.1: a feedback design at an infinite ratio "would need infinite negative amplification"; feed-forward, "since the slope for a limiter approaches –1, implementing limiting is not a problem". |

Smooth branching is taken, not the decoupled form, because the gain here moves both ways
about a value that is not zero: the decoupled form's `max` assumes a reduction that rests
at 0 and is only ever pushed one way. The paper's line stops at its threshold; continuing
it below, and stopping it at two limits, is this design's and is O1's.

What is left of this question is the maintainer's check of those five rows against the
paper before the card gives equation numbers.

**O3. A hold time before the gain rises.** `expander` waits `hold_frames` after its level
falls before it begins to close. The mirror here would be a count of frames after the gain
last fell during which it may not rise, so that it does not creep up between syllables.
Moore's review (O1's table) describes such a hold-off in a slow AGC for hearing aids; the
papers it reports were not read. Not in this design: the gate holds the gain in a pause, a
release of seconds moves it little between syllables, and each number the stage takes is
one more to pin. It can be added as a member of the spec without changing what the others
mean.

**O4. Where the gain rests.** At unity, so the limits must straddle 0 dB. G.169's clause
7.1.2 bounds the gain a device starts with (at most +4 dB there), which unity meets. The
alternative is a `rest_gain_db` in the spec, for a device that should start where it
usually settles and not take a release time to get there. Not in this design.

**O5. The detector in q15.** Section 8 runs the weighting in the audio's own format. The
loudness meter does not: in q15 it runs K-weighting on q31's ladder, because a q15
biquad's noise at 38 Hz is above what a meter may carry. For a gate set well above that
noise the stage's own format is enough; if the third pull request measures that it is not,
the detector's copy is widened to q31 there, which changes what is asked of `Weighting`
in q15 and nothing in floating point.

## 13. Sources

- Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and
  Analysis", J. Audio Eng. Soc. 60(6), 2012, pp. 399 to 408. Read at
  <https://joshreiss.github.io/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf>.
- ITU-T Recommendation G.169, "Automatic level control devices", 05/2011. Free at
  <https://www.itu.int/rec/T-REC-G.169-201105-I/en>. Pages 15 to 23 were not read.
- ITU-R BS.1770-4, "Algorithms to measure audio programme loudness and true-peak audio
  level", 2015: K-weighting, the channel weights, the -0.691 dB of equation 2. The search
  read the gating clauses in BS.1770-5 (2023); the library's designs are from -4.
- EBU Tech 3341, "Loudness metering: 'EBU mode' metering to supplement EBU R 128
  loudness normalisation": the momentary and short-term windows this stage's mean is not.
- Archibald, "Software Implementation of Automatic Gain Controller for Speech Signal", TI
  SPRAAL1, 2008, <https://www.ti.com/lit/an/spraal1/spraal1.pdf>; and "Automatic Level
  Controller for Speech Signals Using PID Controllers", TI SPRAAJ4, 2008,
  <https://www.ti.com/lit/an/spraaj4/spraaj4.pdf>. Read; nothing is taken from them.
- Moore, Trends in Amplification 12(2), 2008, pp. 103 to 112,
  <https://pmc.ncbi.nlm.nih.gov/articles/PMC4111434>. Read through a summary; nothing is
  taken from it.
- Not retrieved: Reiss and McPherson, "Audio Effects" (2014), ch. 6; Zölzer, "Digital Audio
  Signal Processing"; Lyons, "Understanding Digital Signal Processing", section 13.30;
  Stone and others, J. Acoust. Soc. Am. 106, 1999, pp. 3603 to 3619, which Moore reports.
