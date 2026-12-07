# `agc`: the design

<!-- Copyright 2026 Timothy Place -->

The working design of `agc<S, Ch, Weighting>` (PLAN.md D59 and section 3.5), in enough detail
to build from. It is a document with a short life: when the stage's last pull request lands,
its card, its requirements (`requirements/agc.sdoc`) and its guide page are the record, and
this file is removed there (section 12).

This is its third form. The first was audited on 2026-12-05 and the second on 2026-12-06;
`docs/audits/` holds both audits and the response to each. The second audit found the
arithmetic sound and the surface buildable, and found that the one step the second form had
added past the first audit's remedy made the stage worse. This form takes that step back.
On 2026-12-06 the maintainer decided the eight things section 13 put to him, each as proposed.
Nothing is built yet.

## 1. Where it stands

| | |
|---|---|
| Accepted, 2026-12-05 | The shape: one gain for all channels, the level a mean square, the powers of the channels added. `Weighting` as a stage type. The charter's "dynamics without a side chain" read as allowing a filter inside the detector. Mean square only, no peak detector. The name `agc`. |
| Accepted, 2026-12-06, after the first audit | The gate tested on a fast mean as well as the slow one, a frame that is not finite moving nothing, and the limits stated as numbers. A programme is leveled toward a loudness, with what each kind of material comes out at stated; the stage does not claim one loudness. The citations as section 14 has them. In fixed point the detector's copy is Q4.27 and `Weighting` is a stage over that port. |
| After the second audit | The gate is the one accepted above, and no more. The numbers of section 5 are measured on speech-like signals whose syllables differ in level, by ITU-T P.56's measure beside the plain one. What needed no decision is fixed (the response lists it). |
| Accepted, 2026-12-06, after the second audit (section 13) | D-A: the gain's step carries its rounding. D-C: a stage is constructible from its design, together with the stage it holds where it holds one. D-D: the gain rests at unity. D-E: the gate stands as the stage's own, named so. D-F: `float` refuses no time for being long. D-G: the 512 bytes follow the weighting's. D-H: the example's times. D-I: the names, and a microphone's high-pass in the audio, ahead of the stage. No third audit of the whole. |
| After the audit of the integer method, 2026-12-07 | Section 9's method stands, revised by what the audit found: the power floored once, `make()`'s refusals worded on the rounded word, the gate's top held, the limits stated as bounds, the requirements carried by one rule, that in fixed point a time is the time its step runs (the response lists it). |
| Accepted, 2026-12-07, after the audit of the integer method (section 13) | F-A: a time whose step rounds to 0 in Q0.32 is refused. F-B: a gate whose units round to 0 is refused, every refusal being of the rounded word. F-C: the example's strip in q31 runs in Q4.27 between two conversions, its high-pass included. F-D: the fixed-point numbers are named `_coefficient` for what they hold. F-E: a fixed-point weighting runs in place over the copy, and one that cannot is refused at compile time. |
| Built | The first pull request (`float` and `double`) and the second (the example, the C ABI's section, the notebook, the harness's rows and the guide's page). `docs/sketches/agc/` is a model of section 4 and of section 9's integers, throwaway evidence. |

## 2. What it is, and what it is not

A leveler. It measures the level of its input, slowly, and while there is signal it moves one
gain so that the level settles at a target. Two uses shaped it:

- **A microphone.** A talker near or far, loud or quiet, brought toward one level. The gain
  does not move in a pause, so the room's noise is not raised between sentences.
- **A programme.** Speech, music and effects brought toward one loudness. The detector is
  K-weighted and its channels weighed as ITU-R BS.1770-4 weighs them, so the target is in
  LUFS.

Five things it is not. Each is one or two of the eight limits on its card (section 8), with
a number from section 5:

- **Not a detector of speech.** The gain moves when the signal is at or above a gate, a
  level the caller sets and the stage does not change. Noise above the gate is leveled as
  speech is. A talker within 10 dB of the gate is under-leveled. The gate must stand above
  the peaks of the room's noise, which for anything but white noise are several dB above its
  level.
- **Not a loudness normalizer.** BS.1770's integrated loudness is one number for a whole
  programme, applied as one gain. This stage moves its gain within the programme, raises a
  quiet scene toward the target, and brings different materials out at different loudnesses,
  0.7 to 4.0 dB apart in the model by the times and by the input's level.
- **Not a limiter.** Nothing looks ahead. At an onset the output is over the target by the
  gain held less the gain the new level asks for, for some hundreds of milliseconds. A
  `limiter` after it holds a ceiling, not the target.
- **Not quick.** Its times are of the frames on which the gain moves, and in speech those
  are under half of all frames. From rest a quiet talker is reached in 10 to 30 seconds, and
  after a short loud sound the gain is low for seconds of the speech that follows.
- **Not per channel.** One gain, from the sum of the channels' powers: the same signal in
  two channels reads 3.01 dB above one.

And one thing about the weighting: it shapes what is measured and nothing else. What it
keeps out of the level (rumble, say) is still in the output, raised by the whole gain.

## 3. The surface

```cpp
// catenae/agc_design.h

/// What an agc is designed from. agc_spec{} is a stage that does nothing: a gate at 0 dB
/// and both limits 0.
struct agc_spec {
    double target_db;          ///< the level the output is brought toward
    double max_gain_db;        ///< the most it raises, 0 or above
    double min_gain_db;        ///< the most it lowers, 0 or below
    double gate_db;            ///< the gain moves only while the level is at or above this
    double integration_frames; ///< the mean's time constant
    double gate_frames;        ///< the envelope's time constant
    double attack_frames;      ///< the gain's time constant when it falls
    double release_frames;     ///< the gain's time constant when it rises
    double reference_db;       ///< added to every level: 0, or -0.691 for levels in LUFS
    // a constexpr with_<member>() for each, by detail::with
};

template <typename T, std::size_t Ch>
struct agc_numbers;            // section 6

template <typename S, std::size_t Ch>
class agc_design {             // made only by make() or from_table()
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
class agc : public one_to_one_immediate, private detail::agc_detector<S, Ch, Weighting, Block> {
  public:
    using input_port     = port<S, Ch>;
    using output_port    = port<S, Ch>;
    using detector_port  = port<detail::agc_detector_sample_t<S>, Ch>;   // S, or q4_27 in fixed point
    using design_type    = agc_design<S, Ch>;
    using weighting_type = Weighting;
    using state          = /* the detector's: section 7 */;
    using workspace      = /* the detector's: no_workspace when unweighted */;

    static constexpr bool is_in_place = true;

    // Unweighted only.
    explicit constexpr agc(const design_type& design) noexcept;
    static expected<agc, status> make(const agc_spec& spec) noexcept;
    static expected<agc, status> make(const agc_spec& spec, const typename design_type::weights_type& weights) noexcept;

    // With a weighting only.
    constexpr agc(const design_type& design, const Weighting& weighting) noexcept;
    static expected<agc, status> make(const agc_spec& spec, const Weighting& weighting) noexcept;
    static expected<agc, status> make(const agc_spec& spec, const typename design_type::weights_type& weights,
                                      const Weighting& weighting) noexcept;
    constexpr const Weighting& weighting() const noexcept;
    constexpr Weighting&       weighting() noexcept;   // to change between calls, as inject's generator()

    constexpr const design_type& design() const noexcept;
    constexpr void               set_design(const design_type& design) noexcept;   // between calls

    void        reset(state& st) const noexcept;
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept;
};

template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct is_stage<agc<S, Ch, Weighting, Block>> : std::true_type {};

template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct holds_view<agc<S, Ch, Weighting, Block>> : holds_view<Weighting> {};   // false when unweighted

template <typename S, std::size_t Ch, typename Weighting, std::size_t Block>
struct is_chain<agc<S, Ch, Weighting, Block>> : is_chain<Weighting> {};       // false when unweighted
```

How "only" is written. Each constructor, each `weighting()` and each `make()` is a
constrained template (`std::enable_if_t` on a defaulted parameter), so only its own form's
exist, `std::is_constructible` tells the truth, a second argument in braces is not
ambiguous, and the class can be instantiated explicitly. One more `make()`, a template over
any arguments, is chosen only when none of those fits, and its body asserts with catenae's
own message ("an agc with a weighting is made with it: make(spec, weighting); one without
is made without"). Tried on GCC 13.3 and Clang 18.1 at C++17, 20 and 23:

```sh
g++ -std=c++17 -Wall -Wextra -Werror docs/sketches/agc/make_forms.cpp -o /tmp/make_forms && /tmp/make_forms
g++ -std=c++17 -DBAD1 docs/sketches/agc/make_forms.cpp   # make(spec) on a weighted stage: the one assertion
g++ -std=c++17 -DBAD2 docs/sketches/agc/make_forms.cpp   # make(spec, weighting) on an unweighted one: the same
```

The stage derives from `one_to_one_immediate`, which costs no byte with the design the first
member (the second audit's prototype). `state` and `workspace` are the names of the
detector's own, not nested declarations. The sample type is first and always written.
`Block` on the unweighted stage changes nothing but the type's name.

`holds_view` and `is_chain` follow the weighting's, as `named`'s follow its stage's. What
that means for the 512 bytes of a configuration: around a chain the stage is exempt, around
one stage the two together are held to 512 bytes (D-G).

A stage that names a `design_type` is "constructible from one" (CAT-STAGE-014). The
unweighted stage is. The weighted stage is constructible from its design and its weighting
and from no less, and the contract's sentence is changed to say so (D-C).

As it is used:

```cpp
// A microphone at 48 kHz: the audio is high-passed ahead of the stage, and a limiter follows.
const auto level = agc<float, 1>::make(agc_spec{}
                                           .with_target_db(-20.0)
                                           .with_max_gain_db(24.0)
                                           .with_min_gain_db(-12.0)
                                           .with_gate_db(-50.0)
                                           .with_integration_frames(9600.0)
                                           .with_gate_frames(480.0)
                                           .with_attack_frames(12000.0)
                                           .with_release_frames(150000.0));
auto strip = chain(high_pass) | *level | limiter<float, 1, 48>{ceiling};

// A stereo programme leveled toward -23 LUFS.
const auto k       = k_weighting_design<float>::make(48000.0);       // a biquad_design<float, 2>
const auto leveled = agc<float, 2, biquad<float, 2, 2>>::make(
    agc_spec{}
        .with_target_db(-23.0)
        .with_reference_db(-0.691)
        .with_max_gain_db(12.0)
        .with_min_gain_db(-12.0)
        .with_gate_db(-50.0)
        .with_integration_frames(19200.0)
        .with_gate_frames(480.0)
        .with_attack_frames(48000.0)
        .with_release_frames(144000.0),
    biquad<float, 2, 2>{*k});
```

These are the numbers section 5 measures, and the example's (D-H). The first
design's microphone weighted its detector with a high-pass, which was the maintainer's own
example of a weighting. The first audit showed that the rumble it kept out of the level was
still in the audio and was raised 19 dB, so here the microphone's high-pass is a stage ahead
of the `agc`, in the audio, and the stage is unweighted (D-I). The
example that ships pins its own numbers and the guide's page says where each came from.

## 4. The method, frame by frame

Levels are in nepers, the natural logarithm of an amplitude, as the other dynamics stages'
are (`dynamics_design.h`). A mean square is in units of full scale squared; its level is
half its logarithm.

The state is five values of S: the envelope `q`, the mean square `m`, the gain `g` in
nepers, the gain's carry `e`, and the gain as it is applied, `a`. For each frame, in this
order, with `x` the input frame, `w` the weighted frame (section 7; `x` itself when
unweighted) and `n` the design's numbers:

```text
1.  p = sum over c of n.weights[c] * (w[c] * w[c])     the frame's power, in S, c ascending
2.  if p is not finite: go to 6                         nothing of the detector or the gain moves
3.  q = q + n.gate_step * (p - q)                       the envelope, a fast mean square
    if q < 2^-64: q = 0
4.  m = m + n.mean_step * (p - m)                       the mean square, a slow one
    if m < 2^-64: m = 0
5.  if q >= n.gate and m >= n.gate:                     there is signal: the gain moves
        L = 0.5 * log(m)                                the level, nepers
        d = clamp(n.target - L, n.min_gain, n.max_gain) the gain asked for
        c = (d < g) ? n.attack_step : n.release_step
        y = c * (d - g) - e                             the step, less what the last one left over
        t = g + y
        if t is between g and d, either included:
            e = (t - g) - y                             what this step left over
            g = t
        else:
            e = 0                                       never past d, and never the wrong way
            if t is past d: g = d
        if |g| < 2^-64: g = 0 and e = 0
        a = exp(g)                                      on every frame on which the gain moves
6.  out[c] = x[c] * a   for each c
```

What each step fixes, and why:

- **1. The channels' powers add**, each weighed, as BS.1770-4's equation 2 adds them. The
  target and the gate are levels of that sum: one signal in two channels is read 3.01 dB
  above the same signal in one, so a stereo stage with the mono stage's numbers settles each
  channel 3.01 dB lower and its gate sits 3.01 dB lower against each channel. A caller who
  wants the mean of the channels gives each a weight of 1 / Ch, weighted or not.
- **2. A frame whose power is a NaN or infinite moves nothing.** Each of its samples is
  still multiplied by the gain. A `float` sample above about 1.8e19 has an infinite square
  and is such a frame. The test reads the exponent's bits, as `sanitize` does, so a compiler
  told that no value is a NaN (`-ffinite-math-only`) cannot remove it.
- **3. The envelope** is a one-pole mean of the power with a short time constant,
  `gate_frames`: about 10 ms. It answers one question, whether there is signal now. Below
  2^-64 (-192.7 dB as a power, the family's `k_dynamics_rest`) it is 0, so after silence it
  rests exactly and no subnormal is held, whatever the host flushes.
- **4. The mean** is the same form with a long time constant, `integration_frames`, and
  runs on every finite frame. It is the compressor paper's RMS detector (its equation 10)
  and, with K-weighting and 19200 frames at 48 kHz, BS.1771-1's momentary loudness (its
  Annex 2: equation 2 of BS.1770 through a first-order low-pass of 400 ms before the
  logarithm; its Table 5 gives that filter's coefficient). A step is -expm1(-1 / tau), tau
  in frames, made in double: the paper's 1 - alpha (its equation 7), tau the time to
  1 - 1/e of a step. That 1 - 1/e is of the power: after one time constant the level is
  2.0 dB short of a rise of 20 dB or more, and less short of a smaller one. A time of 0
  makes a step of 1, which is instant.
- **5. The gain moves only while both means are at or above the gate.** The envelope falls
  under the gate within milliseconds of a signal's end, and from then the gain keeps its
  bits, while the slow mean goes on falling toward the room's level. This is the first
  audit's remedy for its finding 1: with the slow mean alone tested, the gain rose after
  every passage until that mean had fallen to the gate. The slow mean is tested too so that
  an onset after silence does not move the gain before there is a level to move it by.

  The gate is compared as a mean square, `n.gate` = 10^((gate_db - reference_db) / 10), and
  `n.target` is (target_db - reference_db) in nepers. Both means are at least the gate when
  the logarithm is taken, so its argument is never 0.

  The gain asked for, `d`, is the line of slope -1 through the target, stopped at the two
  limits.

  The smoothing of `g` toward `d` is the paper's smooth branching form (its equation 16):
  one step when the gain falls, another when it rises. The paper's Conclusion prefers its
  smooth decoupled form for a compressor and says the branching one "could be used in order
  to have more detailed knowledge of the effect of the time constants, although this may
  yield discontinuities in the slope of the gain curve when switching between attack and
  release phases". Knowing what each time does is what a leveler's card needs, and section
  5 measures them.

  It is written `g + c * (d - g)`, with the complement alone, so a coefficient and its
  complement cannot be rounded apart. And it carries its rounding: `y`, `t` and `e` are
  Kahan's compensated sum (1965), which adds to `g` in each frame what the frames before
  could not. Without it a `float` gain stops as soon as its step is under half an ulp of
  itself, 0.10 dB short at a release of 96000 frames and 3.0 dB short at 2.88 million; with
  it the gain arrives. The step is taken only if it lands between the gain and `d`; if the
  carry would take it past `d` the gain is `d`, if the carry would take it the wrong way
  the gain stays, and either way the carry is dropped. So a gain that has arrived stays:
  there is no cycle. This is D-A.

  Below 2^-64 in magnitude the gain is 0 and its carry with it, the family's rule: a gain
  falling toward a `d` of exactly 0 would otherwise shrink forever. Where `d` is not 0 the
  gain arrives at it by its own rounding and needs no rule. `a` is the gain as a factor,
  made again on every frame on which the gain moves and on no other, so a frame the gate
  holds costs neither `log` nor `exp`. (As drafted it was made only when `g` changed; the
  first pull request takes it on each such frame, as the card's Arithmetic row says.)
- **6. One gain for every channel.** At `g = 0`, `a` is `exp(0)`, exactly 1, and the output
  is the input bit for bit. A frame's gain includes that frame's own power when the gain
  moves: latency is exactly 0.

What happens when a signal stops. The output of silence is silence at once. The envelope
needs `gate_frames` x ln(q / gate) frames to fall to the gate, q where it stood: 4420 frames
from 40 dB over the gate at the example's 10 ms. Over those frames the gain still moves, and
because the mean is falling it moves up: by 0.03 dB in that case. Then the gain's bits stay,
the mean falls on, and both means reach exactly 0 in a finite number of frames. There is no
hold time (the first design's O3): section 5, "A pause", is why none is needed.

Two smoothers stand in series, the mean in the linear domain ahead of the gain computer and
the gain's own in the log domain after it. The paper prefers one detector, in the log domain
after the gain computer, and says of one ahead of it that the attack lags. Here the lag is
wanted: the level is a loudness, not a peak, and the first smoother is what makes it one.
The time the output takes to answer a step is neither time constant alone, and section 5
measures it.

A steady tone: the mean of a sine's square ripples at twice its frequency, and because the
gain falls faster than it rises the ripple biases the settled gain down. The battery
measures the bias at the example's times over tones from 50 Hz and the card states the
number it prints. A signal of constant power (a square wave, DC) has none and pins the
static line exactly.

## 5. What it does, by the model

`docs/sketches/agc/model.cpp` is section 4 in double, one channel, unweighted, at 48 kHz,
with the gate above ("B" in its output), the first design's ("A") and the second form's
("C") for comparison. Every number in this section is from `docs/sketches/agc/measure.sh`
(`model.txt` beside it is what it printed), the section's name in brackets. The signals are
synthetic and nothing was listened to. The microphone's numbers are section 3's: target
-20 dB, limits +24 and -12 dB, gate -50 dB, integration 9600 frames, gate time 480, attack
12000, release 150000.

The speech-like signal is syllables of noise under a raised cosine, four a second, in words
and sentences with pauses of 0.5 to 3 s. Each syllable's level is drawn about the talker's
with a standard deviation of 5 dB, unless a row says 0. Its output is measured two ways: the
level of the frames that are syllables, and the active speech level of ITU-T P.56's method
B, which counts the gaps between words and so reads 0.8 to 1.6 dB lower.

**A pause** `[pause]`. A passage for 60 s, then 10 s of noise at -60 dB. The gain's rise:

| Passage | The first design's gate | This one |
|---:|---:|---:|
| -10 dB | +9.68 dB | +0.030 dB |
| -20 dB | +5.61 dB | +0.017 dB |
| -30 dB | +2.49 dB | +0.008 dB |
| -40 dB | +0.46 dB | +0.002 dB |

What is left is the gain's movement while the envelope falls to the gate. It grows with the
envelope's time: 0.001 dB at 2 ms, 0.004 at 5 ms, 0.017 at 10 ms, 0.067 at 20 ms, 0.41 at
50 ms `[gate]`. Across the pauses of the speech-like signal the rise is 0.00 dB on every
row below.

**Speech** `[speech]`. 120 s over white room noise at -56 dB, the last 90 s measured,
against the target of -20 dB:

| Talker | Syllables' spread | Syllables out | P.56 level out | Movement within a sentence |
|---:|---:|---:|---:|---:|
| -12 dB | 0 dB | -20.15 dB | -20.99 dB | 0.79 dB |
| -26 dB | 0 dB | -20.22 | -21.08 | 0.65 |
| -40 dB | 0 dB | -20.42 | -21.41 | 0.41 |
| -12 dB | 5 dB | -20.28 | -21.04 | 3.78 |
| -26 dB | 5 dB | -20.86 | -21.64 | 4.15 |
| -40 dB | 5 dB | -21.79 | -23.41 | 2.96 |

Three talkers 28 dB apart come out within 1.5 dB of each other by the syllables and 2.4 dB
by P.56. Within a sentence the gain follows the syllables: by 3 to 4 dB when their levels
differ as a talker's do. At these times the stage is also a slow compressor of syllables,
which G.169's Appendix I.3.2 warns of ("If the time constant is too short, it could lead to
the loss of emphasis on words and phrases"). Only an attack of seconds takes that under
2 dB, at the price of the onset below `[times]`:

| Integration | Attack | Syllables out | P.56 level out | Movement within a sentence | A 20 dB onset within 3 dB after |
|---:|---:|---:|---:|---:|---:|
| 50 ms | 100 ms | -23.31 dB | -24.09 dB | 5.69 dB | 208 ms |
| 200 ms | 250 ms | -20.86 | -21.64 | 4.15 | 564 ms |
| 200 ms | 500 ms | -20.05 | -20.83 | 3.50 | 993 ms |
| 400 ms | 500 ms | -19.56 | -20.34 | 3.22 | 1121 ms |
| 200 ms | 3125 ms | -17.38 | -18.17 | 1.75 | 5684 ms |

(The talker at -26 dB, release 150000 frames; all twelve rows are in `model.txt`.) Where
the syllables settle moves with the times because two errors pull opposite ways: the mean
has fallen in each gap and reads the next syllable low, which asks for too much gain, and
the gain falls faster than it rises, which rides the peaks. The second row is where they
nearly meet for this signal. That is a fact about the signal as much as the stage, and the
card says "toward", not "at".

**The gate's window** `[window]`. The gate is fixed at -50 dB. As the talker falls toward it,
with the room far below and the most gain raised to 60 dB so that the limit plays no part:

| Talker above the gate | Syllables out | P.56 level out | Under the first row |
|---:|---:|---:|---:|
| 30 dB | -20.72 dB | -21.47 dB | |
| 20 dB | -21.03 | -21.80 | 0.3 dB |
| 14 dB | -21.33 | -22.09 | 0.6 |
| 10 dB | -21.70 | -22.47 | 1.0 |
| 6 dB | -22.53 | -23.31 | 1.8 |
| 2 dB | -24.68 | -25.46 | 4.0 |

Near the gate only the louder syllables move the gain. On three recordings the second
audit's reviewer found 1 dB of loss nearer 20 dB above the gate than 10; the model's speech
has no quiet consonants. As the room rises toward the gate (talker at -26 dB), the gain's
rise across a pause, mean and largest:

| Room under the gate | White noise | Pink noise | Babble of six |
|---:|---:|---:|---:|
| 8 dB | 0.00, 0.00 dB | 0.00, 0.00 dB | 0.02, 0.23 dB |
| 6 dB | 0.00, 0.00 | 0.00, 0.00 | 0.06, 0.37 |
| 4 dB | 0.00, 0.00 | 0.03, 0.18 | 0.42, 0.76 |
| 2 dB | 0.00, 0.00 | 0.32, 0.74 | 1.42, 2.65 |
| 0 dB | 4.87, 7.14 | 3.82, 5.49 | 3.24, 4.87 |

So the gate belongs 10 to 20 dB below the quietest talker to be served and above the room
by the peaks of its envelope: 2 dB for white noise, 6 for pink, 8 or more for voices. A room
within 15 to 25 dB of that talker has no such place. That is the limit of a fixed gate.
G.169's noise tests put noise above any gate that would pass its speech, and are not met.

**A short loud sound** `[cough]`. A talker at -36 dB, and 150 ms of noise at -6 dB half a
second into a pause. The gain is +15.7 dB before it and +4.9 dB at its end; it is lowest,
-0.2 dB, a quarter second later, when the mean has passed. The talker resumes 2.2 s after
the sound; 2 s after he resumes the gain is +6.2 dB and 6 s after, +7.8 dB. A 150 ms sound
costs the following speech 8 dB for longer than 6 s, because the release runs only while he
speaks. A smaller distance between the limits is the only lever.

**A fluctuating signal** `[bias]`. Noise at -30 dB, against the -20 dB target: steady, it
settles at -20.04 dB; fully modulated at 1 Hz, at -21.69; at 2 Hz, -21.19; at 4 Hz, -20.69;
at 8 Hz, -20.36. The gain falls 12.5 times faster than it rises, so it rides the peaks of
the level.

**A programme** `[materials]`. Four materials fed at one loudness (BS.1770-4's gating over a
plain mean square) to the programme's numbers of section 3, target -23 dB. The output's
loudness less the target:

| Fed at | Attack | Release | Steady noise | Dialogue | Music | Effects | Spread |
|---:|---:|---:|---:|---:|---:|---:|---:|
| -30 dB | 0.1 s | 2 s | -0.03 dB | -1.15 | -0.64 | +0.05 | 1.19 |
| -30 dB | 0.5 s | 3 s | -0.02 | -0.41 | -0.44 | +0.28 | 0.72 |
| -30 dB | 1 s | 3 s | -0.01 | +0.25 | -0.26 | +0.50 | 0.76 |
| -30 dB | 3 s | 3 s | -0.00 | +1.42 | +0.13 | +0.92 | 1.42 |
| -30 dB | 10 s | 10 s | -0.00 | +1.29 | +0.21 | -0.14 | 1.43 |
| -23 dB | 1 s | 3 s | -0.01 | +0.71 | -0.26 | +0.93 | 1.19 |
| -16 dB | 1 s | 3 s | -0.01 | +3.76 | -0.26 | +2.00 | 4.02 |

No choice of times removes the spread: a leveler's gain is the mean of what each moment
asks for, and a loudness is the level of the mean power. The last row is the gate's window
again: fed at -16 dB, the dialogue's own room noise stands at the gate and is leveled. With
K-weighting and other materials the second audit's reviewer measured 2.1 to 3.5 LU. This is
what "leveled toward a loudness, with its offsets stated" means; the example pins the
offsets of its own row and the guide's page prints them.

**An onset** `[onset]`. Noise settled at -46 dB, the gain at +24 dB, then a step up. To
-26 dB the output is 18.0 dB over the target at the onset, within 3 dB after 564 ms and
within 1 dB after 857 ms. To -6 dB it is 38.0 dB over, 18 dB above full scale, and within
3 dB after 918 ms; the least gain then leaves it 2.0 dB over for good. The overshoot is the
gain held less what the new level asks for before the limits stop it. A smaller
`max_gain_db` bounds it.

**From rest** `[start]`. From reset the gain is unity, and the times count only the frames
on which the gain moves:

| Signal | The gain moves on | Within 3 dB of the gain asked for after | Within 1 dB after |
|---|---:|---:|---:|
| Steady noise at -36 dB | every frame | 5.2 s | 8.6 s |
| Speech at -36 dB | 0.43 of the frames | 9.8 s | 12.8 s |
| Steady noise at -44 dB | every frame | 6.6 s | 10.0 s |
| Speech at -44 dB | 0.25 of the frames | 29.4 s | not in 120 s |

This is D-D.

**The rate of rise** `[rise]`. From the least gain to the most, the largest rise in any one
second is 7.80 dB; the release alone bounds it at 9.86 dB, (24 + 12) x (1 - exp(-48000 /
150000)). G.169's clause 7.1.2 asks for no more than 10 dB in the second that holds the
first adjustments after a reset to unity. From unity the most rise is 24 dB, which a release
of 1.86 s meets; the example's 3.125 s meets it from the least gain too.

**A frame that is not finite** `[unread]`. After 40 s of NaN frames the envelope, the mean
and the gain have the bits they had.

**The gain in `float`** `[stall]`. The worst distance from the gain asked for after 60 time
constants, over moves between -12 and +24 dB:

| Release, frames | At 48 kHz | `a*g + c*d` | `g + c*(d - g)` | Compensated, as step 5 |
|---:|---:|---:|---:|---:|
| 4800 | 0.1 s | 0.008 dB | 0.005 dB | 0.000000 dB |
| 96000 | 2 s | 0.077 | 0.099 | 0.000000 |
| 480000 | 10 s | 0.672 | 0.497 | 0.000000 |
| 2880000 | 60 s | 3.733 | 2.982 | 0.000000 |

**Settled** `[settle]`. Steps 3 to 5 in `float` and in `double`, with their rests, on a
constant power for 60 release times and 60 integration times. In both the gain is exactly
the gain its own mean asks for, and the next thousand frames leave the gain's and the mean's
bits as they were. In `double` that is the gain the power asks for to nine decimals of a dB.
In `float` it is 0.0024 dB from it at an integration of 9600 frames, 0.0049 at 19200 and
0.033 at 131,072, which is the mean's own rounding (section 6), not the gain's.

## 6. The design

```cpp
/// An agc's numbers: levels in nepers, mean squares, and one-pole steps.
template <typename T, std::size_t Ch>
struct agc_numbers {
    T                 target;       ///< the target less the reference, nepers
    T                 gate;         ///< the gate less the reference, as a mean square, above 0
    T                 max_gain;     ///< nepers, 0 or above
    T                 min_gain;     ///< nepers, 0 or below
    T                 mean_step;    ///< -expm1(-1 / integration_frames), in (0, 1]
    T                 gate_step;    ///< the envelope's
    T                 attack_step;  ///< the falling gain's
    T                 release_step; ///< the rising gain's
    std::array<T, Ch> weights;      ///< each channel's weight in the sum, 0 or above, not all 0
};
```

In `float` with two channels that is 40 bytes. A step is the complement the family's
`dynamics_one_pole` already returns; the coefficient itself is not kept, since no step uses
it.

The designer is compiled, in double, beside its siblings in `src/dynamics_design.cpp`, where
the one-pole and the level checks it shares are: `detail::agc_scalars_of(const agc_spec&)`
returns the eight scalars or a status, and the header's `make()` rounds them and the weights
to S and then checks, in S, what rounding can break. The channel count stays out of the
compiled code.

`make()` returns:

| Status | For |
|---|---|
| `invalid_argument` | a NaN anywhere; an infinite target, gate, reference or gain limit; `max_gain_db` below 0 or `min_gain_db` above 0; a time that is negative or infinite; a weight that is negative or not finite; every weight 0 |
| `out_of_range` | target less reference or a gain limit beyond 200 dB in magnitude, as the family's levels are; gate less reference above 200 dB or below -190 dB, under which the envelope's rest would decide and not the gate; a weight that is infinite, or every weight 0, once rounded to S; a step that is 0 or subnormal once rounded to S |

Each bound itself is accepted. The limits straddle 0 dB because the gain rests at unity
(D-D): a design whose limits excluded unity would start outside them.

`from_table(numbers)` checks, in S, what the struct's comments say (finite; the gate above
0; the limits on their sides of 0; each step in (0, 1] and not subnormal; the weights not
negative and not all 0) and reaches `check::table_rejected`, or does not initialise a
constant, as the family's do. The ranges in dB are `make()`'s alone: a table is its
author's.

The `float` mean. The mean's step is not compensated: it is taken on every frame, a real
signal's power differs from the mean in every frame, and its rounding then averages out. On
a constant power it stalls short, to first order within 4.34 x 2^-24 x
`integration_frames` dB of the power: 2.6e-7 dB a frame. The model's `[settle]` measures
2.5e-7 dB a frame at 9600, 19200 and 131,072 frames; the second audit measured 2.61e-7 at
262,144, just past the first-order figure. The card states the number the battery prints,
with room for the `float` logarithm's own 1e-5 dB at short times. Whether `make()` refuses
a long time in `float` over this was D-F: it does not.

## 7. The weighting

`Weighting` is `unweighted`, or a type that meets all of these, each a `static_assert` with
its own message and its own compile-fail case:

| Asked of it | Why |
|---|---|
| its own type, not const or volatile (`detail::held_t`) | it is held and can be assigned, as `named`, `steady` and `parallel` hold theirs |
| a stage: `is_stage<Weighting>` | it is run through the stage contract |
| its input port is `detector_port` | it reads the detector's copy of the input |
| its output port is `detector_port` | the level is taken of what it writes |
| its ratio is 1:1 | every frame in has a weighted frame |
| it is frame-synchronous | the weighted frame arrives in the same call |

The last four hang from a helper that is specialised on `is_stage<Weighting>`, so a type
that is not a stage fires the one assertion that says so and no trait is read of it (the
second audit's prototype gave 21 errors without the helper).

`detector_port` is `port<S, Ch>` in `float` and `double`. In fixed point it is `port<q4_27,
Ch>` whatever S is (section 9), so there a weighting is written `biquad<q4_27, Ch, 2>`.

Nothing is asked of its latency or its tail. A recursive filter, whose latency is not exact
and which `parallel` therefore cannot align by type, is as good here as any: its delay moves
the level, which is slow, and never the audio. In `float` and `double` it need not run in
place: it is run from the input into the workspace. In fixed point it runs over the copy
(section 9, choice F-E).

```cpp
// detail::agc_detector<S, Ch, Weighting, Block>, with a weighting
struct state {
    level_type envelope;                               ///< q
    level_type mean;                                   ///< m
    level_type gain;                                   ///< g, nepers
    level_type carry;                                  ///< e
    level_type applied;                                ///< a, exp(g)
    typename stage_traits<Weighting>::state weighting;
};

struct workspace {
    std::array<detector_value, Block * Ch>      weighted; ///< the detector's copy of a block
    typename stage_traits<Weighting>::workspace inner;    ///< the weighting's own
};
```

The unweighted detector is the other partial specialisation: the five values, no weighting
state, `no_workspace`, no copy, no member for a weighting.

`run` takes a call in pieces of at most `Block` frames, as `inject` and `planar_section` do:
the weighting is run over the piece from `in` into `ws.weighted`, and is checked at the
audit level to have written as many frames as it read; then the frames of the piece go
through section 4. In place, `out` is `in`: the piece's weighted copy is complete before any
of its frames is written, so the weighting never reads a frame the gain has touched. The
output is the same bits for any `Block` and any division into calls, because the weighting's
is (it is a stage) and section 4 is frame by frame.

`reset` zeroes the first four values, sets the applied gain to 1 and brings the weighting's
state to rest through `stage_traits<Weighting>::reset`. The stage writes `reset` and does
not declare `rests_at_zero`.

`weighting()` gives the stage's own weighting, to change between calls with its own
`set_design()`. What the weighting's state does under a new design is that stage's promise,
not this one's.

A weighting that a NaN poisons (any recursive filter) writes NaN from then on: every later
frame moves nothing, and the gain holds where it was until `reset`.

## 8. The contract's numbers

The card, in the pilot's form (no `Method` or `Rationale` row, no decision named by number):

| Contract | |
|---|---|
| Ports | `port<S, Ch>` in and out |
| Ratio | 1:1, in place, input group 1 |
| Configured | an `agc_design<S, Ch>` and the weighting, by value; `set_design()` and `weighting()` between calls |
| State | the envelope, the mean square, the gain, its carry and the gain as applied, and the weighting's state; at rest the first four 0 and the last 1, by `reset` |
| Workspace | `Block` frames of the detector's copy and the weighting's own; none when unweighted |
| Arithmetic | in S, with the runtime's `log` and `exp` for S: one of each on a frame on which the gain moves, neither on any other; the sums stay in `float` in the `float` stage, as `compressor`'s do |
| Latency | exactly 0: a frame's gain includes that frame's power |
| Tail | 0 frames: silence in is silence out |
| Formats | `float` and `double`; q15, q31 and Q4.27 in the third pull request |
| Contraction | pinned with it off, as the family is |
| Limits | the eight below |

The limits. This list is the card's, PLAN.md 3.5's and the requirements of kind Limit
(section 10), one requirement each, in this order:

1. The gate tests level and does not move. Noise at or above it is leveled as any signal.
2. A signal within 10 dB above the gate is under-leveled, by 1 dB at 10 dB and 4 dB at
   2 dB, and the gate must stand above the peaks of the room's noise.
3. A signal whose level fluctuates settles off the target by an amount that depends on the
   material, the times and the input's level. The stage levels toward a loudness and does
   not normalize to one.
4. Nothing looks ahead. An onset is over the target by the gain held less the gain the new
   level asks for, for the time the integration and the attack take.
5. The times are of frames on which the gain moves. From rest, and after a short loud
   sound, speech waits several times the release for its gain.
6. The channels' powers add. The target and the gate are levels of the sum.
7. A frame whose power is not finite moves nothing, and a weighting it poisons is heard
   again only after `reset`.
8. In `float` the mean stops short of a constant power, by 2.6e-7 dB for each frame of
   `integration_frames`.

`set_design()` applies from the next call to the state as it stands. The limits bound where
the gain goes, not where it is: a gain outside a new design's limits moves inside them by
its attack or release over the frames on which it moves, and holds over the others.

The compiler. The carry is ordinary floating-point arithmetic, which a compiler told that
it may reassociate (`-ffast-math`, `/fp:fast`) may remove. The stage's contract is pinned as
the battery is built, with contraction off and no such option; under one the gain's arrival
falls back to the plain form's (section 5, `[stall]`). That is an assumption of use and gets
its row in `docs/assumptions.md`. Step 2's test does not depend on it.

## 9. Fixed point (the third pull request)

Decided, because the first pull request's types depend on it:

- **The detector's copy is Q4.27**, whatever S is: a q15 sample shifted left 12, a q31
  sample shifted right 4 and rounded half up, a Q4.27 sample as it is. `Weighting` is a
  stage over `port<q4_27, Ch>`. Four bits of headroom hold K-weighting's shelf, which a copy
  in S did not (the first audit measured a full-scale 10 kHz sine under-read by 2.5 dB in
  q31), and K-weighting can be made in Q4.27 at every rate, which it cannot in q15:

  ```text
  g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild/generated/include \
      docs/sketches/agc/k_weighting_formats.cpp build/libcatenae.a
  k_weighting_design at  32000 Hz: q15 made, q31 made, q4_27 made
  k_weighting_design at  44100 Hz: q15 refused, q31 made, q4_27 made
  k_weighting_design at  48000 Hz: q15 refused, q31 made, q4_27 made
  k_weighting_design at  96000 Hz: q15 refused, q31 made, q4_27 made
  ```

  (8, 16, 88.2 and 192 kHz are in its output too: q15 is made up to 32 kHz and refused from
  44.1 kHz, the other two are made at all eight.)

In the first pull request the fixed-point stage is what the dynamics stages were before
their integers were written: its contract is instantiated for q31 in `tests/q31_traits.cpp`,
as every stage's is, and its arithmetic does not compile. `agc<q31, Ch>` names its ports,
its ratio, a state and a workspace; `reset`, `run`, `make()` and `from_table()` each assert,
with one message, that a fixed-point `agc` arrives with its profile. So that the first pull
request fixes nothing the integers may contradict (the first audit's finding 16),
`agc_design<S, Ch>` in fixed point has no public numbers: no `numbers_type`, no `numbers()`.
The second form had the type itself refuse to compile, which the plan's rule for fixed
point does not allow.

The integer equations are proposed below, built in a model beside the method in `double`
(`docs/sketches/agc/fixed_model.cpp`, which `fixed_measure.sh` builds against the library and
runs in about a minute and a quarter; `fixed_model.txt` is its output). They were audited on
2026-12-07 (`docs/audits/2026-12-07-agc-fixed-point.md`, 28 findings, the method sound bit for
bit), and this section is revised by what the audit found (the response,
`docs/audits/2026-12-07-agc-fixed-point-response.md`, says what was done for each). Five
choices in them were the maintainer's, and he made each as proposed on 2026-12-07 (section
13).

### The integer method, as proposed

Per frame, in the order of section 4. A frame's copy x[c] is Q4.27 (above); a step's a is
-expm1(-1 / tau) in Q0.32, rounded half away from 0, in (0, 2^32], held as its complement
k = 2^32 - a, exp(-1 / tau) in Q0.32, a uint32 that is 0 for a time of 0. The dynamics family
holds exp(-1 / tau) in Q0.31 as its coefficient; the extra bit halves a time's rounding at the
same cost, one 32 by 32-bit product either way.

| Step | In integers |
|---|---|
| The copy | `convert<S, q4_27>`'s bits of the input (the audit compared a million of each): a q15 sample shifted left 12, a q31 one shifted right 4 and rounded half up, a Q4.27 one as it is. |
| The power | p = floor((the sum over c of w[c] x x[c] x x[c]) / 2^s), w[c] the weight in Q2.14 (a uint16), s = 16 + ceil(log2 Ch), Ch at most 65536 (a `static_assert`). The sum is exact and floored once: each square's two 32-bit halves are multiplied by the weight and summed over the channels, the high sum shifted left 32 - s and the low right s. p is below 2^62, and full scale squared is 2^P, P = 52 - ceil(log2 Ch). |
| The envelope and the mean | Each a uint64 y with a uint32 carry r: y becomes y + floor((a (p - y) + r) / 2^32) and r the remainder, computed as p + floor((r - k (p - y)) / 2^32), whose products are 32 by 32 bits. |
| The gate | The gain moves while the envelope and the mean are both at or above the gate, G = 10^((gate_db - reference_db) / 10) x 2^P in the power's units, rounded half away from 0. A gate of 2^62 units or more is held at 2^62, which no mean reaches. |
| The level | L = (log2(m) - P) / 2 in bits of amplitude, Q8.24: `log2_q8_24` of the 32 bits from m's leading one, plus their place, the halving floored. |
| The gain asked for | d = target - L within [min_gain, max_gain], each in bits of amplitude, Q8.24. |
| The gain's step | g becomes d + floor((e - k (d - g)) / 2^32) and its carry e the remainder: g + floor((a (d - g) + e) / 2^32), with e a uint32, k the attack's when d < g and the release's otherwise, and d - g widened to 64 bits before the product. |
| Applied | `exp2_q4_27(g)`, on a frame on which the gain moves. |
| The output | `apply_q4_27(x, applied)` to S's word: one rounding half up, saturated; at g = 0 the input bit for bit. |

A signed value is shifted right with `shift_right`, as the library writes every such shift
(`scripts/check_shifts.py`); the model writes `>>`.

The state in fixed point is the envelope and the mean, each a uint64 with its uint32 carry; the
gain, an int32 in Q8.24, with its uint32 carry; and the gain applied, an int32 in Q4.27: 40
bytes, alignment 8. At rest all of them are 0 but the gain applied, 2^27. A carry here is what
the floor took from a step, added into the next, the integer form of the gain's carry in
`float` (the glossary's row gains the sentence). The first pull request declared five int32
there; this replaces them. The workspace's copy is a block of Q4.27 words, `storage_t` of the
detector's sample: the first pull request declared the sample type itself, which in fixed
point is the tag `q4_27`, one byte a sample (`fixed_measure.sh workspace`: 129 bytes where two
stereo sections want 516). In fixed point the input is in S's word and the weighting reads
Q4.27, so the copy is made first and the weighting runs over it in place (choice F-E); for
S = q4_27 the input is the copy. `agc_numbers<std::int32_t, Ch>` is specialised with the
target, the limits and the gate in the units above, the four complements k, and the weights
(choice F-D).

No arithmetic of the stage is floating point, and nothing in it calls the maths library: the
log and the exp are the log domain's polynomials. A frame's power is three 32 by 32-bit
products a channel, the square and its two halves by the weight; each mean, two (on Arm,
UMULL, UMULL and MLA); a frame on which the gain moves adds one, a `log2_q8_24` and an
`exp2_q4_27`. The audit counted a prototype on the M4F and the M33 under QEMU: 160 instructions
a stereo frame under the gate and 392 while the gain moves, where `compressor<q31, 2>` takes
261, with no library call for 64-bit arithmetic and no software double. `log2_q8_24`'s own
leading-zero count runs over a word the 64-bit search has already normalised; an entry for such
a word would save 22 of the 392.

### What the model measured

Each row is the first audit's finding and what the method does about it, with the model's
section that measures it (`docs/sketches/agc/fixed_measure.sh SECTION`).

| Finding | What the method does | Measured |
|---|---|---|
| 12, the means' resolution | 52 - ceil(log2 Ch) bits below full scale, and a carry: the one-pole has no dead band at any time, and reaches a constant power exactly. | `static`: steady noise from -110 to 0 dB, integrations of 2400 to 2.88 million frames, in each format, against double: at worst 1.0e-4 dB. A mean floored with no carry reads 0.014 dB low at 2.88 million frames and -70 dB. `settle`: after a constant, the envelope and the mean are the power exactly, and later frames change no bit. |
| 14, the gain's stall | The carry kept: the step never passes the gain asked for, and reaches it exactly. | `stall`: with the carry the gain arrives, rising and falling, at releases of 12000 to 2.88 million frames, after 17.9 times its time; floored, a rise stops 0.004 dB short at 12000 and 1.03 dB short at 2.88 million. `split`: the one-pole and the gain's step in the complement's form are 128-bit arithmetic's bits on two million random steps each, and none passes what it moves toward. |
| 15, the power's widths | Each weight times its square exactly, the sum floored once. | `widths`: at Q4.27's largest sample and Q2.14's largest weight the power is below 2^62 for 1 to 16 channels, and on a million random frames each it is 128-bit arithmetic's. The square shifted before it is weighted (the first draft) reads 0.72 to 0.74 dB low at -110 dB and 0.008 dB at -90, in q31 and Q4.27 (`static`). `floor`: sixteen channels each under a unit, summed above a gate of 3 units, move the gain on 469762 frames floored once and on none floored a channel at a time (double's, 470666). |
| 17, a mean of 0 | The level is taken only of a mean at or above the gate, which `make()` holds at one unit or more, so `log2_q8_24` never sees 0 and no floor is needed. | `silence`: ten seconds of zeros from rest leave the mean 0 and the gain applied 1, the gain moving on no frame. |
| 16, the statuses | Below. | `edges`, `limits`. |

And beside double, on the example's two sets of numbers:

```text
docs/sketches/agc/fixed_measure.sh steps
  q15    the gain at each step's end +19.589 -0.009 -12.000 +9.406 +9.423 dB; beside double at worst 6.15e-06 dB;
         the output beside double's at worst -96.3 dB of full scale (0.50 of its LSB), 1161 frames past the word;
         the gain moved on 2305240 frames, double's on 2305240; beside double at the integer's own steps,
         rounded to Q0.32, the gain at worst 3.98e-07 dB
docs/sketches/agc/fixed_measure.sh programme
  Q4.27  the gain at each step's end +11.778 -1.369 -12.000 +5.130 +5.142 dB; beside double at worst 2.17e-05 dB;
         the output beside double's at worst -130.1 dB of full scale (41.94 of its LSB), 0 samples past the word;
         the gain moved on 2304929 frames, double's on 2304929; beside double at the integer's own steps,
         rounded to Q0.32, the gain at worst 3.59e-07 dB
```

The gains at the steps' ends agree to three decimals across the formats, and each format is
compared with double fed its own rounded input. q31's output is within -137.6 dB of full scale
of double's on the steps and -130.2 dB on the programme. On these signals the gain moves on the
frames double's moves on. That is measured, not guaranteed: at the gate's edge a copy rounded
half up reads the two signs of one amplitude as two powers, and the audit saw a frame more or
fewer on K-weighted dialogue, at most 5.3e-5 dB of gain, so the battery records the counts it
measures and pins none. What is left between the integer and double is the times' rounding to
Q0.32: given the integer's own steps, double's gain is within 4e-7 dB, a little over one unit
of Q8.24 (3.6e-7 dB). `kweight`: the programme's K-weighted copy reads within 4e-7 dB of
double's in every format, a full-scale 10 kHz sine among the signals.

To rest after a signal stops (`rest`): each mean is exactly 0 within tau_q (ln v + 1) + 3
frames, v its value in the power's units and tau_q the time its step runs (below), which the
float card's tau (44.5 + ln v), v in full scale squared, contains; and the gain moves on at most
tau_q ln(q / (G - 1)) frames after the passage, q the envelope and G the gate in units, at a
gate of two units or more, and tau_q (ln q + 1) + 3 at a gate of one. Both follow from
Y' <= rho Y + a for Y = y 2^32 + r and rho = 1 - a / 2^32, and no row of `rest` passes either;
the float card's ceil(gate_frames ln(q / gate)) is passed by 5 frames at a gate of 45 units and
277 at one. The first draft's "1.02 tau ln v" was the ratio at one value: from 2 units it is
2.17.

### What fixed point adds to `make()`, and its limits

`make()` refuses, with `out_of_range`, what the integers cannot hold, each on its word rounded
half away from 0, as the dynamics family rounds:

| Refused | Why |
|---|---|
| A `max_gain_db` whose word is 4 bits or more, from +24.0823996 dB | `exp2_q4_27` takes a gain below 4 bits, Q4.27's 16. |
| A weight whose word is 65536 or more, from 4 - 2^-15, or one above 0 whose word is 0, below 2^-15 | The weight's uint16, which would hold 65536 as 0, and a channel the float stage weighs that the integer one would not. |
| A gate whose units round to 0: below half a unit, -159.55 dB less the reference at one channel, -156.54 at two, -147.50 at sixteen | The level would be taken of a mean of 0 (choice F-B). |
| A time whose step rounds to 0 in Q0.32, above 2^33 frames, about 8.6e9 | A step of 0 holds a mean or the gain still (choice F-A). |

A gate of 2^62 units or more, from +30.10 dB less the reference at one channel, +33.11 at two
and +42.14 at sixteen, is made and held at 2^62, a gate no mean reaches: a gate above every
power never opens in `float` either, and the family makes a threshold no q31 input reaches.
The target needs nothing new: Q8.24 holds 128 bits of amplitude, 770 dB, and the design's bound
is 200. No `min_gain_db` is refused: a gain below -168.6 dB is applied as 0.

`from_table()` in fixed point refuses, as the family's `valid_fixed` does (a constant is not
initialised; at run time it reaches `check::table_rejected`): a target or a least gain outside
the family's `fixed_level` (200 dB in magnitude), a least gain above 0, a most gain below 0 or
at 4 bits or more, a gate below one unit or above 2^62, and weights all 0. Any uint32 is a
complement k, a step in [1, 2^32].

The card's limits in fixed point, each a bound, each printed by the model:

- **Times.** A time runs at its step in Q0.32, tau_q = -1 / ln(1 - a / 2^32), off the time
  asked by up to tau / 2^33 of it: 0.0012% at 10^5 frames, 1.2% at 10^8 (35 minutes at
  48 kHz), 12% at 10^9 (`limits`). Every requirement that names a time holds in fixed point of
  tau_q: against it the gain covers its distance within one unit of Q8.24, its rise in 48000
  frames is within 2.1e-8 dB of 017's bound, and a mean within one unit of the power, where
  against the time asked 015's 1e-6 of the distance is passed at 2.88 million frames and 017's
  1e-5 dB at a release of 150007.75 (`bounds`).
- **The gate** is rounded to the power's units, within -10 log10(1 - 1 / (2u)) dB of the gate
  asked, u its units (`edges`): 0.0048 dB at -130 dB less the reference at one channel and
  0.0097 at two, 0.51 dB at -150 at one and 1.09 at two; a gate between half a unit and one is
  made at one, up to 3.01 dB above it.
- **The level.** A mean of u units is within two units under the power's mean and one over
  (`floor`: at most 1.35 under and 0.55 over), so near the power's least unit the level reads
  low by up to -10 log10(1 - 2 / u) dB: 0.019 dB at -130 dB and one channel, 2.6 dB at -150.
  The model's mean at -150 dB reads 0.13 dB low at one channel and 0.33 at two.
- **The gain applied** is within half a unit of Q4.27 of the gain, so far below unity it is
  coarse: from -168 to -167 dB it is up to 5.44 dB above it, and below -168.6 dB it is 0, the
  input muted (`exp2`). `exp2_q4_27` is within 3.24e-6 dB of the gain over every value from
  -40 dB to the most, and `log2_q8_24` within 6e-8 bits of `log2` (1.8e-7 dB of the level),
  so the log domain is not what is measured above.
- **The output** saturates at the word in every format: full scale in q15 and q31, 16 in
  Q4.27. A gain above 0 dB on a signal near full scale clips there, where `float` writes past
  1.0 for a limiter after it to take, for as long as an onset's overshoot lasts (limit 4) and
  by at most the most gain over the input's peak: on the microphone's steps 1161 frames of the
  2.88 million in q15 and in q31, none in Q4.27 (`steps`).
- **A weight** is held in Q2.14, so a small one is rounded coarsely: a weight between 2^-15
  and 2^-14 is held as 2^-14, up to 3 dB of its channel's power.
- **A Q4.27 input above full scale** is its own copy, and has none of the four bits of
  headroom: K-weighting in Q4.27 under-reads a 10 kHz sine at 11 full scales by 0.27 dB, at
  14 by 1.57 dB and at 15.99 by 2.46 dB, and reads it exactly at 10 (`kweight`).

And one promise apart from the limits: a Q4.27 input within full scale, at a gain below 4
bits, never reaches 16 out.

### The requirements in fixed point

In fixed point a time in any requirement is tau_q, the time its step runs. Each requirement of
section 10 is carried so:

| Requirement | In fixed point |
|---|---|
| 001 to 006, 009, 012, DESIGN-001, DESIGN-003, DESIGN-005 | Their WHEN is narrowed to `float` and `double`, and each has a fixed-point form numbered after 041: the copy and the power (001), the envelope and the mean (002, 003), the gate in units (004), the level and the gain asked for (005), the gain's step (006), the output as `apply_q4_27` of `exp2_q4_27(g)` (009), when a signal stops with the bounds above (012), the numbers of choice F-D (DESIGN-001), the refusals above (DESIGN-003) and the table's checks (DESIGN-005). |
| 007, 008, 010, 011, 019, 020, 023, 025 to 030, 032, DESIGN-002, DESIGN-004 | As they stand, in every format: "keeps its bits" holds of the integers. |
| 013 | Its form: all 0 but the gain applied, 2^27. |
| 014 | Its form: settled, the means are the power and the gain the gain asked for, exactly. |
| 015, 017 | As they stand, of tau_q; 015 within 1e-6 of the distance or one unit of Q8.24. |
| 016 | Its form: within one unit of the power, of tau_q. |
| 018 | Its form: the weighting reads the Q4.27 copy. |
| 021 | Its form: each fixed format beside `double` within 1e-4 dB on every frame (‡, the battery's number). |
| 022 | Its form: the programme in Q4.27 at its target within 0.05 LU. |
| 024 | Its form: unweighted in q31 with two channels, 48 bytes of configuration, 40 of state and no workspace; with `biquad<q4_27, 2, 2>`, 128, 136 and 516 on x86-64. |
| 031 | Withdrawn, with `tests/compile_fail/agc_fixed_point_run.cpp` and its control. |
| 033 to 038, 041 | The method's, standing in every format; the battery runs each in q31 beside `double`. |
| 039 | Narrowed to `float` and `double`: in fixed point every frame is finite. |
| 040 | `float`'s. |
| New, of kind Limit | The times, the gate, the level, the gain applied, the output, a weight and a Q4.27 input above full scale, as above. |
| New, of kind Promise | A Q4.27 input within full scale never reaches 16 out. |

The battery (`tests/test_agc_fixed.cpp`) carries the model's sections that check bits
(`split`, `widths`, `silence`, `settle`, `stall`, `rest`, `edges`) against the stage itself,
and its scenarios against the `double` stage; it records the frames on which the gain moves
and pins none, and tests the gate's edge in the integer's own units.

## 10. The requirements, as drafted

The first pull request wrote these into `requirements/agc.sdoc`, which is now their home: its
numbers are the battery's, in place of every † and ‡ below, and where it and this table
differ, it is right. The table stays as the audits read it.

`requirements/agc.sdoc`, in the form `gain.sdoc` and `handoff.sdoc` have: each a UID, a
TITLE, a KIND, a WHEN and a THEN that can be read without this document, one promise each,
cited by `// @relation(CAT-AGC-nnn, scope=function)` above a test (never `scope=file`, which
StrictDoc 0.33.0 reads only in a file's first comment). A number marked † is the model's, in
double; the first pull request replaces it with the number its own battery prints in `float`
and in `double`. A number marked ‡ is not known until that battery has run, and the model's
figure beside it is a guide. "The microphone's times" are spelled out in each requirement
that uses them: an integration of 9600 frames, a gate time of 480, an attack of 12000 and a
release of 150000.

| UID | Title | Kind | WHEN | THEN |
|---|---|---|---|---|
| CAT-AGC-001 | A frame's power | Promise | A frame is taken. | Its power p is the sum over the channels, in ascending order, of weight[c] x (w[c] x w[c]), w the weighted frame, or the input frame when there is no weighting, accumulated in S. |
| CAT-AGC-002 | The envelope | Promise | A frame's power is finite. | The envelope q becomes q + gate_step x (p - q), gate_step = -expm1(-1 / gate_frames); under 2^-64 it is 0. |
| CAT-AGC-003 | The mean | Promise | A frame's power is finite. | The mean m becomes m + mean_step x (p - m), mean_step = -expm1(-1 / integration_frames); under 2^-64 it is 0. |
| CAT-AGC-004 | When the gain moves | Promise | A frame's power is finite and, after 002 and 003, the envelope and the mean are both at or above the gate, 10^((gate_db - reference_db) / 10) as a mean square. | The gain takes the step of 005 and 006. With either exactly at the gate it does. |
| CAT-AGC-005 | The gain asked for | Promise | The gain moves. | d is (target_db - reference_db) in nepers, less half the natural logarithm of m, no more than max_gain and no less than min_gain. |
| CAT-AGC-006 | The gain's step | Promise | The gain moves. | With c the attack's step when d < g and the release's otherwise, y = c x (d - g) - e and t = g + y. If t is between g and d, either included, e becomes (t - g) - y and g becomes t. Otherwise e becomes 0, and g becomes d if t is beyond d and is unchanged if not. Then, if g is under 2^-64 in magnitude, g and e are 0. |
| CAT-AGC-007 | Toward, and never past | Promise | The gain has taken a step. | It lies between the gain before the step and d, either included, or is 0 where one of those is within 2^-64 of 0. |
| CAT-AGC-008 | A frame on which the gain does not move | Promise | A frame's envelope or mean is below the gate, or its power is not finite. | The gain and the carry keep their bits. When the power is not finite the envelope and the mean keep theirs too. |
| CAT-AGC-009 | The output | Promise | A frame is taken. | Each of its samples is multiplied by exp(g), g as the frame's own steps left it, every channel by the same value. |
| CAT-AGC-010 | Unity | Promise | The gain is 0 nepers. | The output is the input bit for bit. |
| CAT-AGC-011 | Any division into calls | Promise | One input is cut into calls of any sizes, 0 included, at any `Block`, in place or not, with a weighting or without. | The output is the same bits. |
| CAT-AGC-012 | When a signal stops | Promise | Digital silence follows a passage that left the envelope at q, above the gate. | The output is silence at once. The gain moves on at most gate_frames x ln(q / gate) of its frames, rounded up, and keeps its bits on every later one. The envelope and the mean are each exactly 0 after at most tau x (44.4 + ln v) frames ‡, tau its time constant and v the value it had. |
| CAT-AGC-013 | Rest | Promise | `reset` has run over any bytes. | The envelope, the mean, the gain and the carry are 0, the gain applied is 1, and the weighting's state is its own reset's. |
| CAT-AGC-014 | Settled | Promise | In `double`, a signal of constant power P, at least 1 dB above the gate, has run for 60 times the longest of the design's four times. | The gain is exactly the gain its mean asks for and within 1e-9 dB † of clamp(target - L(P), min_gain, max_gain); each later frame leaves the gain's and the mean's bits unchanged. |
| CAT-AGC-015 | The times of the gain | Promise | The mean's and the envelope's steps are 1, and the power steps from one constant to another, both above the gate. | N frames after a step that asks for less gain the gain has covered 1 - exp(-N / attack_frames) of the distance, and after one that asks for more, 1 - exp(-N / release_frames), each within 0.1% †. With a time of 0 the gain is within one ulp of the gain asked for after one frame. |
| CAT-AGC-016 | The times of the means | Promise | The power steps from 0 to a constant P. | N frames later the mean is P x (1 - exp(-N / integration_frames)) and the envelope P x (1 - exp(-N / gate_frames)), each within 1e-6 of P ‡ in `double`. |
| CAT-AGC-017 | The rate of rise | Promise | The gain is within its design's limits. | Over any R frames it rises by no more than (max_gain_db - min_gain_db) x (1 - exp(-R / release_frames)), within 1e-5 dB ‡: 9.86 dB in a second for limits of +24 and -12 dB and a release of 150000 frames at 48 kHz. |
| CAT-AGC-018 | The weighting is the detector's alone | Promise | The stage has a weighting. | The level is taken of what a stage of the weighting's configuration writes, from its own reset, over the input; the output is the input times the gain, with nothing of the weighting's response or delay in it. |
| CAT-AGC-019 | A design set between calls | Promise | `set_design()` is called between calls. | The next call runs the new design over the state as it stands. |
| CAT-AGC-020 | A gain outside new limits | Promise | A design is set whose limits exclude the gain as it stands. | The gain moves inside them by the attack or the release over the frames on which it moves, and keeps its bits over the others. |
| CAT-AGC-021 | `float` beside `double` | Promise | The `float` stage and the `double` one read the same input, none of whose passages rests within 0.1 dB of the gate. | Their gains agree within ‡ dB on every frame. |
| CAT-AGC-022 | A steady programme at its target | Promise | The weighting is the K-weighting sections at 48 kHz, the weights BS.1770-4's, the reference -0.691 dB, the integration 19200 frames, the attack 48000 and the release 144000, and the input a 997 Hz tone 10 dB under the target and above the gate. | After 30 s the momentary loudness `loudness_meter` reads on the output is the target within 0.05 LU †. |
| CAT-AGC-023 | The audit level | Promise | The build checks at the audit level. | `run` checks that `out` holds as many values as `in` (`check::index_out_of_range`), that the two are one buffer or do not overlap (`check::buffers_overlap`), and that the weighting wrote as many frames as it read (`check::invariant`). |
| CAT-AGC-024 | What it holds | Promise | The stage's types are measured. | Unweighted in `float` with two channels: 40 bytes of configuration, 20 of state, no workspace. With a `biquad<float, 2, 2>` as the weighting: the three sizes the battery prints ‡, the workspace holding `Block` x `Ch` samples and the weighting's own. |
| CAT-AGC-025 | The weighting's own type | Promise | `Weighting` is const or volatile. | The type does not compile, with `detail::held_t`'s message. |
| CAT-AGC-026 | A weighting is a stage | Promise | `Weighting` is neither `unweighted` nor a stage. | The type does not compile, with the one message that says so. |
| CAT-AGC-027 | The weighting's ports | Promise | `Weighting`'s input port, or its output port, is not the stage's `detector_port`. | The type does not compile, with a message for each. |
| CAT-AGC-028 | The weighting's frames | Promise | `Weighting`'s ratio is not 1:1, or it is not frame-synchronous. | The type does not compile, with a message for each. |
| CAT-AGC-029 | The block | Promise | `Block` is 0. | The type does not compile, with the stage's message. (A `Ch` of 0 is refused by the port's own.) |
| CAT-AGC-030 | Each form's own `make()` | Promise | `make()` is called without a weighting on a stage that has one, or with one on a stage that has none. | The call does not compile, with one message that names both forms. |
| CAT-AGC-031 | Fixed point, until it runs | Promise | S is q15, q31 or Q4.27. | The stage's contract is instantiated; `reset`, `run`, `make()` and `from_table()` do not compile, with one message. (Withdrawn by the third pull request.) |
| CAT-AGC-032 | What the stage passes on | Promise | The stage's traits are read. | `holds_view` and `is_chain` are the weighting's, and false when unweighted. |
| CAT-AGC-033 | Noise above the gate | Limit | Noise of steady power at or above the gate, and no other signal. | It is brought to the target as any signal is. |
| CAT-AGC-034 | Near the gate | Limit | Bursts of noise four a second, their levels spread by 5 dB, at the microphone's times, 10 dB and 2 dB above the gate, the limits out of reach. | They settle under where the same bursts 30 dB above the gate settle: by ‡ (1.0 and 4.0 dB by the model). |
| CAT-AGC-035 | A fluctuating signal | Limit | Noise fully modulated at 1 Hz and at 8 Hz, at the microphone's times. | It settles under the target, by 1.7 dB at 1 Hz and 0.4 dB at 8 Hz †. |
| CAT-AGC-036 | An onset | Limit | The level steps up by 20 dB while the gain rests at its most, at the microphone's times. | At the step's first frame the output is over the target by the gain held less the gain the new level asks for before the limits stop it, 18 dB here, and it is within 3 dB after ‡ frames (27072, 564 ms at 48 kHz, by the model). |
| CAT-AGC-037 | The times count the frames on which the gain moves | Limit | From reset, at the microphone's times, the same level is fed as steady noise and as bursts with pauses. | The gain is within 3 dB of the gain asked for after ‡ frames of the noise (5.2 s at 48 kHz by the model, 14 dB above the gate) and only after ‡ of the bursts (9.8 s), the gain having moved on under half of their frames. |
| CAT-AGC-038 | The channels' powers add | Limit | One signal is fed to both channels of a stereo stage and to a mono stage of the same numbers. | The stereo stage's gain settles 3.01 dB lower, within 0.01 dB †. |
| CAT-AGC-039 | A frame that is not finite | Limit | A frame holds a NaN or an infinity, or a `float` sample whose square is infinite. | Its samples are multiplied by the gain and nothing else moves. With a weighting whose state it poisons, the gain keeps its bits on every later frame until `reset`. |
| CAT-AGC-040 | Settled in `float` | Limit | In `float`, a signal of constant power P, at least 1 dB above the gate, has run for 60 times the longest of the design's four times, the integration T frames and no more than 131072. | The gain is exactly the gain its mean asks for, within 3e-7 x T + 1e-5 dB ‡ of the gain P asks for, and each later frame leaves the gain's and the mean's bits unchanged. |
| CAT-AGC-DESIGN-001 | The numbers of a spec | Promise | `make()` is given a spec and weights it accepts. | The numbers are: target and the limits in nepers, the reference taken off the target; the gate less the reference as a mean square; each step -expm1(-1 / frames), 1 for a time of 0; the weights; each rounded once to S. |
| CAT-AGC-DESIGN-002 | What is not a design | Promise | `make()` is given a NaN; an infinite target, gate, reference or limit; a `max_gain_db` below 0 or a `min_gain_db` above 0; a negative or infinite time; a negative or non-finite weight; or weights all 0. | It returns `invalid_argument`. |
| CAT-AGC-DESIGN-003 | What is out of range | Promise | `make()` is given a target less reference or a limit beyond 200 dB in magnitude; a gate less reference above 200 dB or below -190 dB; a weight that is infinite, or weights all 0, once rounded to S; or a step that is 0 or subnormal in S. | It returns `out_of_range`, and accepts each bound itself. |
| CAT-AGC-DESIGN-004 | A table that is a design's | Promise | `from_table()` is given a design's own numbers. | The design it returns has the same bits. |
| CAT-AGC-DESIGN-005 | A table that is not | Promise | `from_table()` is given numbers that are not finite, a gate not above 0, a limit on the wrong side of 0, a step outside (0, 1] or subnormal, a negative weight or weights all 0. | A constant is not initialised; at run time it reaches `check::table_rejected`. |

`tests/test_designs.cpp`'s rows for the spec and the stage cite CAT-STAGE-014, 015 and 017,
as its siblings' do.

The fixed-point requirements are written with the third pull request and take the next
numbers; CAT-AGC-031 is withdrawn there.

## 11. The battery

`tests/test_agc.cpp` and `tests/test_agc_design.cpp`, typed over `float` and `double`. In
CMake they are an image of their own, `catenae_tests_agc`: `catenae_tests` passed the M55's
2 MB of code at the audit level by 900 bytes, and the analyzers were moved out of it for
room. waf has one image, by a glob, and takes the files without a change. The reference is
a model written again in the test from the requirements' own equations, as
`reference_compressor` is, not a call into the stage. Every test cites at least one
requirement, and every requirement is cited.

Times. The rows that pin equations use short times (an integration of 96 frames, a gate
time of 16, an attack of 192, a release of 1920), so they run in thousands of frames on
every leg. The rows that pin the microphone's numbers need its times and up to a few million
frames; they are the hosted legs' (`#ifndef CATENAE_TEST_EMULATED`), as the converters' long
rows are, since `compressor`'s per-frame cost on the soft-float M4 is about 3,560
instructions.

| Test | Pins |
|---|---|
| The stage is its equations: bursts at several levels across the gate, two channels with unequal weights, against the model bit for bit, the five values of the state compared after every call; and the same in place | 001 to 009 |
| The harness's `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`, `chunking_is_bit_exact`, unweighted and with a `biquad` weighting; `Block` of 1, 7 and 64; in place with a weighting | 011, 013 |
| The gate's edge, from a table whose two means' steps are 1, so that each mean is the frame's power exactly: a power one ulp under the gate, at it and one ulp over; and each mean alone under it | 004 |
| The step's bound: from a state set by the test with a carry larger than the step and of each sign, with a time of 0, and at a reversal; the gain between where it was and the gain asked for, the carry 0 where the bound stopped it | 006, 007 |
| The rests: a gain falling toward a gain asked for of exactly 0 is exactly 0 after a counted number of frames, its carry with it; after silence the envelope and the mean are exactly 0; no value of the state is ever subnormal | 002, 003, 006 |
| The hold across calls: a passage, then a level under the gate fed in calls of 1, 17 and 4096 frames; once the envelope is under the gate, the gain's and the carry's bits unchanged throughout | 008, 011 |
| Unity: a design with both limits 0, the output the input's bits | 010 |
| When a signal stops: the output zero at once; the frames on which the gain still moves against the bound; the frames until each mean is exactly 0; the gain's bits unchanged after | 012 |
| The static line: square waves from below the least gain's reach to above the most; the settled gain exactly what its mean asks for; in `double` what the power asks for; in `float` within the bound; the bits still for a thousand frames more | 014, 040 |
| The gain's times, analytically: the means' steps 1, a step of the power down and up; the gain after N frames against 1 - exp(-N / tau) for whole and fractional times; times of 0 | 015 |
| The means' times, analytically: a step of the power from 0; the mean and the envelope after N frames | 016 |
| The rate of rise: from the least gain to the most at the microphone's numbers, the largest rise in any second against the bound | 017 |
| The weighting is the detector's alone: a high-pass weighting and a tone below its cutoff, under the gate with it and over the gate without, the gain held and the output the input times it; and the gain against the model fed by a separate `biquad` stage's output, bit for bit; the same with a weighting that does not run in place, a `mix<S, 2, 2>` | 018 |
| A design set between calls; limits narrowed around a held gain, held while the gain does not move, then inside | 019, 020 |
| `float` against `double` over the bursts, the worst difference recorded | 021 |
| K-weighted, stereo, -23 LUFS, a 997 Hz tone: the output's momentary loudness by `loudness_meter`; with the reference left at 0, 0.69 LU off; and a tone between the gate with the reference and the gate without, which moves the gain only under one | 004, 005, 022 |
| K-weighted over five channels with BS.1770-4's weights against the same with every weight 1: the gain differs by what the surrounds' 1.41 gives | 001 |
| Tones from 50 Hz at the microphone's times: how far under the target each settles, recorded for the card | 035 |
| The audit level's three checks, each reached; the third by a fixture weighting that writes one frame short (`tests/fixtures/`) | 023 |
| Sizes: the configuration, the state and the workspace, unweighted and with a two-section biquad | 024 |
| The traits passed on, with a `biquad` and with a chain as the weighting | 032 |
| White noise above the gate settles at the target | 033 |
| The bursts 30, 10 and 2 dB above the gate, the limits out of reach: where each settles | 034 |
| Modulated noise at 1 and 8 Hz at the microphone's times: where each settles | 035 |
| An onset of 20 dB with the gain held at its most: the first frame's output over the target, and the frames to within 3 dB | 036 |
| From reset, steady noise and bursts at one level: the frames to within 3 dB of the gain asked for, and the share of frames on which the gain moved | 037 |
| One signal in two channels against one | 038 |
| A NaN, an infinity and a `float` 1e20 in a frame: passed times the gain, the five values' bits unchanged; with a `biquad` weighting, the gain's bits unchanged until reset | 008, 039 |
| `test_agc_design.cpp`: the numbers of a spec; each rejection, each bound; `from_table` | DESIGN-001 to 005 |
| `tests/test_designs.cpp`: the stage's surface, `agc_spec`'s setters and that it is an aggregate, the stage's `make()` | CAT-STAGE-014, 015, 017 |
| `tests/q31_traits.cpp`: the contract of `agc<q31, 2>` and of one with a `biquad<q4_27, 2, 2>` weighting | 031 |

The second pull request adds, with the example: the example's programme over four materials
at three input levels, their integrated loudness in and out by `loudness_meter`, the offsets
pinned (035, limit 3); and the microphone through its limiter at an onset.

Mutations the rows are there to catch, from both audits' lists: the weights ignored (the
unequal weights of the first row, and the five-channel row); a weighting reading frames the
gain has written (in place with a weighting); `>` for `>=` at the gate, or one mean left out
of the test (the edge); the attack and the release exchanged in stage and model alike (the
analytic row); the hold lost across calls; the reference ignored, or applied to the target
and not the gate; the step's bound removed; a rest removed; the envelope moved by a frame
that is not finite; `exp` not taken on a frame on which the gain moved (the first row, by the output).

Compile-fail cases, one defect and one `// Expect:` each, each with its control in the
ordinary build:

| Case | Defect | Pins |
|---|---|---|
| `agc_weighting_const.cpp` | `agc<float, 1, const biquad<float, 1>>` | 025 |
| `agc_weighting_not_a_stage.cpp` | `agc<float, 1, int>` | 026 |
| `agc_weighting_input_port.cpp` | `agc<float, 1, mix<float, 2, 1>>`: two channels in, one out | 027 |
| `agc_weighting_output_port.cpp` | `agc<float, 1, mix<float, 1, 2>>`: one in, two out | 027 |
| `agc_weighting_ratio.cpp` | `up2` as the weighting | 028 |
| `agc_weighting_blocks.cpp` | `fft_fir`, 1:1 and not frame-synchronous | 028 |
| `agc_block_zero.cpp` | `agc<float, 1, unweighted, 0>` | 029 |
| `agc_make_without_weighting.cpp` | `agc<float, 1, biquad<float, 1>>::make(spec)` | 030 |
| `agc_make_with_weighting.cpp` | `agc<float, 1>::make(spec, weighting)`, the weighting a `biquad<float, 1>` | 030 |
| `agc_fixed_point_run.cpp` | a call of `agc<q31, 1>`'s `run` | 031 |
| `agc_table_out_of_range.cpp` | a constant from a table with a step of 2 | DESIGN-005 |

## 12. The work, in three pull requests

Each ends with its battery green on every leg, and each changes `PLAN.md` and `CLAUDE.md` to
say what is done.

**First: the design and the stage in `float` and `double`.**

| File | What |
|---|---|
| `include/catenae/agc_design.h` | `agc_spec`, `agc_numbers`, `agc_design` |
| `src/dynamics_design.cpp` | `detail::agc_scalars_of` |
| `include/catenae/agc.h` | `unweighted`, `agc`, its card. The two comparisons of the audit level's overlap check are written in it, as `gain` writes its own |
| `include/catenae/catenae.h` | the two headers (`scripts/check_umbrella.py`) |
| `requirements/agc.sdoc` | section 10 |
| `tests/test_agc.cpp`, `tests/test_agc_design.cpp`, `tests/test_designs.cpp`, `tests/q31_traits.cpp`, `tests/fixtures/`, `tests/compile_fail/agc_*.cpp` and their controls | section 11 |
| `tests/CMakeLists.txt` | the image `catenae_tests_agc`, the compile-fail cases |
| `scripts/build_site.sh`, `.github/workflows/docs.yml` | the requirements' page takes its results from the new image as well as `catenae_tests`, which is the only one they run today |
| `docs/assumptions.md` | the row for a compiler that reassociates (section 8) |
| `docs/contracts/glossary.md` | rows for *weighting*, *leveler*, *envelope*, *carry* and *gain asked for*; *gate* gets the row that tells this sense (a level below which the gain does not move) from the library's others (BS.1770's gating, the expander as a gate, the spectral gate, the harness's gates). The guide's Glossary page prints them |
| `README.md` | the stage in its list, within its budget: it is at 1000 of 1000 words (`python3 scripts/check_budgets.py`), so the sentence that names the dynamics stages gains the name and gives up as many words |
| `docs/contracts/stage.md`, `tests/test_designs.cpp` | CAT-STAGE-014's sentence and its trait, as D-C was decided |
| `PLAN.md`, `CLAUDE.md` | what is done |

**Second: what a reader meets.** In this order, since the page quotes numbers a CI run
measures: the example and the workloads; the run; the records; the page.

| File | What |
|---|---|
| `examples/leveling.h`, `examples/leveling.cpp`, `examples/leveling_tables.h` | the microphone and the programme, each ahead of a `limiter`, their designs as tables |
| `examples/CMakeLists.txt`, `wscript` | the example in both builds |
| `tests/test_agc_design.cpp`, `tests/test_agc.cpp`, `tests/CMakeLists.txt` | the example's tables are what `make()` makes of its specs; the materials' offsets and the onset through the limiter (section 11) |
| `bench/icount/agc_main.cpp`, `bench/icount/dynamics_design_main.cpp` | `agc_f32` (unweighted, two channels), `agc_k_f32` (K-weighted), `callmax_design_agc` |
| `bench/probe/agc_probe.cpp`, `bench/probe/designers_probe.cpp` | the float probe, the stage from tables, so the link-stage gate sees that no image of it links a software double; the designer in the designers' probe. The card's Arithmetic row is checked against its disassembly on the M4F, M33 and M55 and corrected if it is wrong |
| `bench/CMakeLists.txt`, `scripts/ceilings.py`, `bench/ceilings.json`, `bench/baselines.json`, `bench/README.md` | the rows, their numbers copied from the run that measured them |
| `guide/src/leveling.md`, `guide/src/SUMMARY.md` | the page, after Dynamics, written by a spawned agent from the example and the card |
| `capi/leveling.cpp`, `capi/catenae_manifest.h`, `capi/catenae_c.h`, `capi/exports.txt`, `tests/capi/test_capi.cpp` | the C ABI's section and its battery |
| `notebooks/leveling.ipynb` | the gain over a level's steps, a pause, a short loud sound, the materials' offsets, measured through the C ABI |

**Third: q15, q31 and Q4.27.** After its own model and audit (section 9). It changes the
second's example, ratchet file and probe, so it follows the second.

| File | What |
|---|---|
| `include/catenae/agc_design.h`, `include/catenae/agc.h`, `src/dynamics_design.cpp` | the integer arithmetic, `agc_numbers<std::int32_t, Ch>`, `make()` and `from_table()` in fixed point, the workspace a block of Q4.27 words |
| `requirements/agc.sdoc` | section 9's requirements; 031 withdrawn |
| `tests/test_agc_fixed.cpp`, `tests/q31_traits.cpp`, `tests/CMakeLists.txt` | the battery, in `catenae_tests_agc` or, if the M55's 2 MB of code at the audit level asks it, an image of its own beside it |
| `tests/compile_fail/agc_fixed_point_run.cpp` and its control | removed: they were 031's only citation |
| `examples/leveling.h`, `examples/leveling_tables.h`, `tests/test_agc_design.cpp` | the microphone's strip in q31 as choice F-C has it, its designs as tables checked against `make()` |
| `bench/icount/agc_main.cpp`, `bench/icount/dynamics_design_main.cpp`, `bench/probe/` | `agc_q31` in the ratchet, as the family's fixed rows are; a fixed probe set and its link gate, as `dynamics_fixed` has; the fixed designer's row; their numbers copied from the run that measured them, in `bench/baselines.json`, `bench/ceilings.json` and `bench/README.md` |
| `capi/leveling.cpp`, `capi/catenae_manifest.h`, `capi/catenae_c.h`, `capi/exports.txt`, `tests/capi/test_capi.cpp` | q31 rows, as `capi/dynamics.cpp` has; their readers scale the gain applied by 2^-27 |
| `notebooks/leveling.ipynb` | a section for the strip in q31 |
| `guide/src/leveling.md`, `guide/src/fixed_point.md` | "Fixed point does not run yet" rewritten, and the leveler in the list of what runs in integers, by a spawned agent (D53) |
| `docs/contracts/glossary.md` | *carry*: the integer form, what the floor took from a step |
| `PLAN.md`, `CLAUDE.md` | what is done; D59's choices of section 13 |

What becomes of this document: the third pull request removes it and `docs/sketches/agc/`,
and changes PLAN.md's D59 and section 3.5 to point at the card, the requirements and the
guide's page. Until then both are kept, since section 9 is still to be built from. Section
13's decisions are recorded in D59 as each is made; section 14's sources go onto the card
and the guide's page, each quotation checked against its document by whoever writes it
there. The audits and their responses stay in `docs/audits/`.

## 13. Decisions

### Decided 2026-12-06, each as proposed

The maintainer accepted all eight proposals below. Each is kept as it was put, with its
alternatives, so the record shows what was chosen against what.

**D-A. The gain's step in `float`.** In `float` a one-pole written the plain way stops short
of the gain asked for, by about 1 dB for each million frames of release (section 5,
`[stall]`). Three ways out:

- **(a) Carry the rounding**, as step 5 does: Kahan's compensated sum, kept between the gain
  and the gain asked for. One more `float` of state, three more additions and two
  comparisons on a frame on which the gain moves. No release is refused, and the gain
  arrives exactly. It depends on the compiler not reassociating (section 8). **Chosen.**
- **(b) Refuse long releases in `float`.** At a bound of 0.1 dB, releases above 96000 frames
  are refused: 2 s at 48 kHz, 1 s at 96 kHz. The example's own release is past it.
- **(c) Keep the gain in `double` in the `float` stage.** It arrives, but on an FPU of single
  precision (M4F, M33) the step runs in software double on every frame, which the link-stage
  gate exists to refuse.

**D-C. A stage that holds a stage, and CAT-STAGE-014.** "A stage ... whose parameters can
change names a `design_type`, is constructible from one". An `agc` with a weighting is
constructible from its design and its weighting. Proposed: the sentence becomes "is
constructible from one, together with the stage it holds where it holds one", and the trait
in `tests/test_designs.cpp` asks for `(design, weighting_type)` of a type whose
`weighting_type` is a stage, and for `(design)` of every other. The alternatives are a
weighted `agc` that names no `design_type`, which loses `set_design()` for it, and a design
that carries the weighting, which makes the design a template over a stage. This is a
contract's sentence and so his. **The sentence as proposed is chosen.**

**D-D. Where the gain rests.** At unity, so the limits straddle 0 dB. G.169's clause 7.1.2
supports it for its own devices: the gain "should ideally be reset to unity gain at the
start of a call", and no initial gain should exceed +4 dB. Against it, the same
Recommendation's Appendix I.3.2: "The time taken to adjust the gain at the start of a new
call is particularly important", and a low level under too little gain "could render the
first few seconds of speech virtually inaudible". Section 5's "From rest" is that cost here:
10 to 30 s before a quiet talker is within 3 dB. The alternative is a `rest_gain_db` in the
spec, for a device that should start where it usually settles; a caller can also feed the
stage the first seconds twice. **Unity is chosen**, with the times on the card as limit 5.
The member can be added later without changing what the others mean, and a start that is
fast only at first, which the appendix goes on to suggest, is a different stage.

**D-E. The gate, as the stage's own.** The plan asks for published literature, cited.
Section 14 says what each source bears. Three things in section 4 have none: holding a slow
mean's gain by a fast mean at a fixed threshold; a mean in the linear domain ahead of a
branching smoother in the log domain; and a compensated sum inside a recursion, bounded as
step 5 bounds it. The nearest published designs known to the audits were not read: Stone
and others (1999), a slow AGC with a hold timer; Reiss and McPherson's chapter 6;
Zölzer; and Mansbridge, Finn and Reiss (2012), a "hysteresis loudness gate". Two ways:

- **(a) Accept these as the stage's own**, on the evidence of the model and the battery,
  named as its own on the card. The compressor's knee and the limiter's look-ahead have
  sources; the gate here would be the family's first mechanism without one. **Chosen**:
  the mechanism is small, was measured by two audits, and its limits are stated.
- **(b) Read the four first**, and take a published gate if one fits. It costs a day or
  two and may change section 4, which would then want its numbers measured again.

**D-F. What `float` refuses.** Two things stop being exact at long times in `float`. The
mean stops short of a constant power, by 0.03 dB at an integration of 131,072 frames and
0.07 dB at 262,144; a real signal does not show it. The gain arrives exactly at releases to
2^24 frames (5.8 minutes at 48 kHz) and one or two ulps short beyond (the second audit's
measurement). Two ways:

- **(a) Refuse nothing**, and state both on the card (limit 8, and a sentence). `make()`
  still refuses a step that is 0 or subnormal in S. **Chosen**: neither error is audible,
  and a refusal is one more status for a caller to meet.
- **(b) Refuse in `float`** an integration or gate time above 2^17 frames and an attack or
  release above 2^24, with `out_of_range`. The second form was written this way at 2^18,
  without asking.

**D-G. The 512 bytes of a stage that holds a stage.** A configuration is at most 512 bytes
unless it is a chain. An `agc` holds its weighting by value. As drafted its `is_chain`
follows the weighting's, as `named`'s does: around a chain it is exempt, around one stage
the two together are held to 512 bytes. That refuses weightings the library accepts
elsewhere: `mix<float, 11, 11>` is 488 bytes and an `agc` around it 564. `oversample` and
`planar_section` are exempt whatever they hold. **Following the weighting's is chosen**:
a weighting that large is a chain in all but name and can be written as `chain(mix)`, and
the rule then says what it says of every other stage.

**D-H. The example's times.** Section 5's grid is the trade. At 200 ms of integration and
250 ms of attack the microphone comes out nearest its target, the gain moves 4 dB within a
sentence, and an onset is over for half a second. At 400 ms and 500 ms it moves 3.2 dB and
an onset lasts 1.1 s. Under 2 dB of movement needs an attack of seconds, and then an onset
is over for more than 5 s and the syllables settle 2.6 dB over the target. **The first is chosen**
(section 3's numbers), with the movement stated on the guide's page: for a microphone ahead
of a limiter the onset matters more. The release of 150000 frames is just past the 3.07 s
at which the gain rises no more than G.169's 10 dB in a second from its least.

**D-I. The names, and the microphone's weighting.** Names this design brings, for him to
accept or change: `unweighted`; `agc_spec`'s `gate_db`, `gate_frames`, `integration_frames`
and `reference_db`; `detector_port`; `weighting()`. `agc_spec{}` is all zeros, which is a
stage that does nothing (a gate at 0 dB, both limits 0, every time instant); the family's
other specs are not usable at zero either. And D59's row once gave "a high-pass `biquad`
for a microphone" as the example of a weighting, which was his. The first audit measured
that example raising the rumble it kept out of the level by 19 dB, since the weighting is
not in the audio. The row now gives K-weighting alone. **Chosen**: the names as drafted; the microphone
high-passes its audio ahead of the stage, and the guide says in one sentence why a
weighting is not the place for it.

### Decided 2026-12-07, for the third pull request, each as proposed

Five choices in section 9's integers, each put as the eight above were, with a recommendation.
F-A to F-D were put before the audit of 2026-12-07 and again as it corrected them; F-E was new.
The maintainer chose each as recommended on 2026-12-07. Each is kept as it was put, with its
alternatives, and the choice marked.

**F-A. A time too long for Q0.32.** A step a rounds to 0 above 2^33 frames (about 8.6e9, two
days at 48 kHz), and a mean or a gain with a step of 0 never moves. Below that a long time runs
off its own by up to tau / 2^33 of it, 1.2% at 10^8 frames and 12% at 10^9 (at 8.5e9 that
bound is 99%, and the time actually runs 49% off). Every other path refuses a time its word
cannot hold: D-F's chosen option keeps `make()` refusing a step that is 0 or subnormal in S
(CAT-AGC-DESIGN-003), so `agc<float>` refuses a release of 1e38 frames; the family refuses in
every format a time whose coefficient rounds to 1 (`compressor<q31>` a release of 5e9); and the
model refuses a step of 0. The first form of this choice read D-F as refusing nothing and
recommended (a), which the audit found a misreading (its finding 15).

- **(a) Hold a step that rounds to 0 at the least step**, 1 in Q0.32 (2^32 - 1 as the
  complement): no time is refused, and a time past 2^33 frames runs at 4.3e9 frames, a
  release of 10^12 frames 99.6% short. Fixed point would be the one path that runs a time it
  was not asked.
- **(b) Refuse it** with `out_of_range`, as D-F's rule and the family's are, and state on the
  card how far a time below the bound runs off its own. **Chosen.**
- **(c) Refuse a time that runs more than a bound off its own**, 1% say, which some times from
  8.6e7 frames (30 minutes at 48 kHz) do. No other path refuses so.

**F-B. The least gate.** The gate must be at least one unit of the power, or the level could be
taken of a mean of 0. The unit is -156.54 dB less the reference at one channel and -144.49 at
sixteen (`float`'s least is -190 dB). Near it a gate is rounded coarsely, by up to
-10 log10(1 - 1 / (2u)) dB at u units, 0.51 dB at -150 dB and one channel. Neither option of
the first form kept 012 as it was carried (section 9 now bounds it in units at every gate).

- **(a) Refuse a gate whose units round to 0**, as every other refusal is worded on its
  rounded word: the least is half a unit, -159.55 dB at one channel, and a gate between half a
  unit and one is made at one, up to 3.01 dB above it, stated as a limit. **Chosen**: one
  rule for every refusal, and a q15 input's own floor is near -96 dB.
- **(b) Refuse a gate below one whole unit** before rounding: the least is one unit,
  -156.54 dB, and the worst rounding 1.76 dB, a gate of 1.4999 units made at one.
- **(c) A bound where the rounding stays within 0.01 dB**: 217 units, -133 dB at one channel
  and -121 at sixteen.
- **(d) Round the gate up and refuse it below one unit**, so it is never below the gate asked:
  up to 3.01 dB above it just past one unit, and up to 10 log10(1 + 1 / u) at u units, twice
  (a)'s error elsewhere.

**F-C. The example's strip in q31.** Section 12 has the example's microphone in q31. A leveler
in q31 saturates at the word, so on the microphone's steps 1161 frames clip before the limiter
that follows it sees them, where in `float` the limiter takes them. The strip high-passes its
audio first, and a high-pass in q31 saturates too wherever its input reaches full scale: on
noise clipped at the converter, 32970 of 96000 samples, its error against double -24.9 dB,
where in Q4.27 after the conversion it reaches 1.42 full scales and its error is -140.3 dB
(`fixed_measure.sh highpass`).

- **(a) Everything after the conversion in Q4.27**: `convert<q31, q4_27, 1> |
  biquad<q4_27, 1, 1> | agc<q4_27, 1> | limiter<q4_27, 1, 48> | convert<q4_27, q31, 1>`. A
  gain below 4 bits on a signal within full scale never reaches Q4.27's 16, so nothing clips
  ahead of the limiter. Two conversions a sample, the strip's joints in Q4.27, and the q31
  strip no longer bit-transparent at unity, by the conversion's rounding to 27 bits (about
  -168 dBFS). The audit measured it within -77 dB of the `float` strip. **Chosen.**
- **(b) `biquad<q31, 1, 1> | agc<q31, 1> | limiter<q31, 1, 48>`**, with the clipping stated on
  the example. The dynamics example already runs so: a q31 compressor with 6 dB of make-up into
  a q31 limiter (`examples/dynamics_tables.h`), saturating as this would. The audit measured
  it as hard clipping, 3 to 7 dB louder than the `float` strip while it lasts; neither form
  passes the ceiling.

Either way the ratchet's and the probe's rows are of `agc<q31, Ch>`, as the family's fixed rows
are of its stages in q31; under (a) the example's leveler is `agc<q4_27, 1>`.

**F-D. The numbers in fixed point.** The first pull request gave a fixed-point design no
public numbers (the first audit's finding 16); the third gives them.

- **(a) `agc_numbers<std::int32_t, Ch>` specialised**, as `compressor_numbers<std::int32_t>`
  is: `target`, `max_gain` and `min_gain` (int32, bits of amplitude in Q8.24), `gate` (uint64,
  in units of 2^-P of full scale squared), `mean_coefficient`, `gate_coefficient`,
  `attack_coefficient` and `release_coefficient` (uint32, exp(-1 / tau) in Q0.32, 0 for a time
  of 0) and `weights` (uint16 in Q2.14), in the float numbers' order, which keeps it at 48
  bytes, alignment 8. The float names' `_step` is 1 less the coefficient, which these do not
  hold. **Chosen**: each name says what it holds. The family's own fixed numbers keep the
  float names (`attack`, `release`) for a coefficient, so the library would spell the one
  quantity three ways.
- **(b) The float names kept**, `mean_step` and the others, each holding its coefficient: one
  set of names, two meanings.
- **(c) The float names kept, each holding the step itself**, a uint32 in which 0 stands for
  2^32, a time of 0: one set of names and one meaning, and a step the stage turns into its
  complement as it reads it (0u - a).

**F-E. A weighting that does not run in place, in fixed point.** In `float` a weighting runs
from the input into the workspace, so one that does not run in place may weigh (`agc<float, 2,
mix<float, 2, 2>>` compiles). In fixed point the input is in S's word and the weighting reads
Q4.27, so the copy must be made before the weighting runs, and with one block the weighting can
only run over it in place. K-weighting does; `mix`, `convert`, `resample`, `fft_fir` and seven
other stages do not. For S = q4_27 the input is the copy, and the question does not arise.

- **(a) A `static_assert` in q15 and q31**, with one message, that the weighting runs in place
  over the copy; the card's Workspace row and CAT-AGC-011 say so. **Chosen**: no
  weighting this design names needs more, and a second block can be added when one does.
- **(b) A second block** of `Block` x `Ch` Q4.27 words when the weighting does not run in
  place: 512 more bytes at two channels and 64 frames, in those workspaces alone.

### Closed

- **Which gate** (the second form's D-B). The gate is the first audit's remedy, accepted
  2026-12-06. The second form went a step further and stopped the slow mean too; the second
  audit measured that worse on every count but one (section 5's speech rows have both in
  `model.txt`), and it is withdrawn.
- **The citations** (the first design's O1 and O2; accepted 2026-12-06). Section 14 is how
  they stand, corrected by the second audit in three places.
- **A hold time** (O3). Not needed: the gain's rise across a pause is 0.00 dB.
- **The detector in q15** (O5; accepted 2026-12-06). Q4.27 in every fixed-point format.
- **Fixed point in the first pull request.** The contract is instantiated and the
  arithmetic does not compile, as the plan asks of every stage and as the dynamics stages
  did.
- **An adaptive gate.** This design's is fixed, and limits 1 and 2 say what that costs. A
  gate that follows the room is a different detector and is not designed here.

## 14. Sources

What each is cited for, and what is this stage's own. The quotations were checked against
the documents' text by the audits' sources reviewers or by the lead; each is checked again
by whoever puts it on the card.

| Source | Cited for | Not claimed |
|---|---|---|
| Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", J. Audio Eng. Soc. 60(6), 2012, pp. 399 to 408 | The mean square (equation 10). A time constant (equation 7). The smoothing of the gain (equation 16, smooth branching), and its Conclusion on when to use it. A feed-forward line of slope -1 (section 3.1). | Anything about a gate or an AGC: the paper has neither. Its first choice for a compressor is equation 17, not 16, and its preferred place for a detector is not where the mean stands (section 4). |
| ITU-R BS.1771-1, Annex 2 | The mean, where it is K-weighted: BS.1770's equation 2 through a first-order low-pass of 400 ms before the logarithm, on every frame, is its momentary loudness. | That the stage's output has a stated momentary loudness on anything but a steady signal. |
| ITU-R BS.1770-4 | K-weighting, the channels' weights and the -0.691 dB of equation 2. | Integrated loudness, and its gating: the stage's gate is on two running means frame by frame, not on 400 ms blocks, and has no relative threshold. |
| ITU-T P.56 (03/93), method B | A measure: the active speech level the model prints, and the battery where it measures speech-like bursts. | Any part of the method. The stage's gate has no hangover and its threshold is the caller's; P.56 places its threshold 15.9 dB under the level it finds, afterwards. |
| ITU-T G.169 (05/2011) | A maximum gain as a kind of limit and a rate of rise counted over one second (clause 7.1.2); unity at the start (the same clause), and the case against a slow start and against short time constants (Appendix I.3.2); "restricted gain or loss" (clause 5.2). | Its scope: clause 1 excludes "subscriber-based level control devices", which a microphone's is. Its noise tests, A included: their noise stands above any gate that passes their speech. Its clause 7.6, an active level within 1 dB, which the second audit found met for a talker 26 dB above the gate and not for one 14 dB above. Its +15 dB, a network's number. |
| Kahan, "Further remarks on reducing truncation errors", Comm. ACM 8(1), 1965, p. 40 | The compensated sum of step 5 (D-A). | Its use inside a recursion, and the bound: the stage's own. |
| ANSI S3.22, as Moore's review quotes it (Trends in Amplification 12(2), 2008, pp. 103 to 112) | The battery's measure of an onset: the time to within 3 dB after a step up. | The standard itself was not read. |

This stage's own, with no source, and named so on its card (D-E): continuing the line below a threshold and stopping
it at two limits; the minimum gain; holding the gain while a fast mean or the slow one is
under a fixed gate; a mean in the linear domain ahead of a branching smoother in the log
domain; the compensated step and its bound between the gain and the gain asked for.

Read and not used: Archibald's two Texas Instruments white papers (SPRAAL1 and SPRAAJ4,
2008), whose gate is a detector of voice with an estimated noise floor and whose gain
returns toward 0 dB in noise; EBU Tech 3341, whose momentary and short-term windows this
stage's mean is not. Not read: Stone and others, J. Acoust. Soc. Am. 106, 1999, which Moore
reports as a slow AGC with a hold timer; Reiss and McPherson, "Audio Effects" (2014), ch. 6,
which `expander.h` cites for its hold; Zölzer; Lyons; Mansbridge, Finn and Reiss, AES 132nd
Convention, 2012, which the second audit's reviewer names for a "hysteresis loudness gate".

Where they were read:
<https://joshreiss.github.io/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf>,
<https://www.itu.int/rec/R-REC-BS.1771>, <https://www.itu.int/rec/R-REC-BS.1770>,
<https://www.itu.int/rec/T-REC-P.56>, <https://www.itu.int/rec/T-REC-G.169-201105-I/en>,
<https://www.ti.com/lit/an/spraal1/spraal1.pdf>, <https://www.ti.com/lit/an/spraaj4/spraaj4.pdf>,
<https://pmc.ncbi.nlm.nih.gov/articles/PMC4111434>.
