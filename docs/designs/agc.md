# `agc`: the design

<!-- Copyright 2026 Timothy Place -->

The working design of `agc<S, Ch, Weighting>` (PLAN.md D56 and section 3.5), in enough detail
to build from. It is a document with a short life: when the stage's last pull request lands,
its card, its requirements (`requirements/agc.sdoc`) and its guide page are the record, and
this file is removed there (section 12).

This is its second form. The first was audited on 2026-12-05
(`docs/audits/2026-12-05-agc-design.md`, 38 findings); what was done about each is
`docs/audits/2026-12-05-agc-design-response.md`. The method of section 4 is new since that
audit and is to be audited again before anything is built.

## 1. Where it stands

| | |
|---|---|
| Accepted, 2026-12-05 | The shape: one gain for all channels, the level a mean square, the powers of the channels added. `Weighting` as a stage type. The charter's "dynamics without a side chain" read as allowing a filter inside the detector. Mean square only, no peak detector. The name `agc`. |
| Accepted, 2026-12-06, after the audit | The method is changed before anything is built, and audited again. A programme is leveled toward a loudness, with what each kind of material comes out at stated; the stage does not claim one loudness. The citations as section 14 has them (ITU-R BS.1771-1 for the K-weighted detector, the compressor paper for the mean otherwise and for the smoothing, ITU-T G.169 for less than the first design claimed). In fixed point the detector's copy is Q4.27 and `Weighting` is a stage over that port. |
| Open, his to decide (section 13) | D-A, the gain's step in `float`. D-B, which of two gates. D-C, what "constructible from its design" asks of a stage that holds a stage. D-D, where the gain rests. |
| To do before building | The second audit, of sections 4 to 6 above all. |
| Built | Nothing. `docs/sketches/agc/` is a model of section 4, throwaway evidence. |

## 2. What it is, and what it is not

A leveler. It measures the level of its input, slowly, over the frames in which there is
something to measure, and moves one gain so that the level settles at a target. Two uses
shaped it:

- **A microphone.** A talker near or far, loud or quiet, brought toward one level. The gain
  does not move in a pause, so the room's noise is not raised between sentences.
- **A programme.** Speech, music and effects brought toward one loudness. The detector is
  K-weighted and its channels weighed as ITU-R BS.1770-4 weighs them, so the target is in
  LUFS.

Six things it is not, each a limit on its card with a number from section 5:

- **Not a detector of speech.** A frame is measured when the signal's envelope is at or
  above a gate, a level the caller sets. Noise above the gate is leveled as speech is, and a
  talker within a few dB of the gate is under-leveled. The gate is fixed; it does not follow
  the room.
- **Not a loudness normalizer.** BS.1770's integrated loudness is one number for a whole
  programme, applied as one gain. This moves its gain within the programme, and a signal
  whose level fluctuates settles under the target by an amount that depends on the material:
  up to 1.6 dB apart over four kinds, by the model.
- **Not a limiter.** Nothing looks ahead. At an onset the output is over the target by the
  difference between the gain held and the gain the new level asks for, for some hundreds of
  milliseconds. A `limiter` follows it where the output must not pass a ceiling, and that
  limiter works hard for that long.
- **Not per channel.** One gain, from the sum of the channels' powers: the same signal in
  two channels reads 3.01 dB above one.
- **Not instant from rest.** It starts at unity gain and takes seconds to reach a far level.
- **Not a filter of the audio.** `Weighting` shapes what is measured and nothing else. What
  it keeps out of the level (rumble, say) is still in the output, raised by the whole gain.

## 3. The surface

```cpp
// catenae/agc_design.h

/// What an agc is designed from. agc_spec{} is a stage that does nothing: a gate at 0 dB
/// and both limits 0.
struct agc_spec {
    double target_db;          ///< the level the output is brought toward
    double max_gain_db;        ///< the most it raises, 0 or above
    double min_gain_db;        ///< the most it lowers, 0 or below
    double gate_db;            ///< a frame whose envelope is below this is not read
    double integration_frames; ///< the level's time constant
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

How "only" is written. The two constructors and the two `weighting()` are constrained
templates (`std::enable_if_t` on a defaulted parameter), so `std::is_constructible` tells
the truth about each form. The `make()` overloads are plain members whose bodies assert the
form with catenae's own message ("an agc with a weighting is made with it: make(spec,
weighting)"), since a member of a class template is not instantiated until it is called.
The audit's prototype built the first of these this way, clean under the strict warning
sets at C++17, 20 and 23.

The stage derives from `one_to_one_immediate`, which costs no byte with the design the
first member (104 and 120 bytes either way in the audit's prototype). `state` and
`workspace` are the names of the detector's own, not nested declarations. The sample type
is first and always written. `Block` on the unweighted stage changes nothing but the type's
name.

The 512 bytes of a configuration: `is_chain` follows the weighting's, so an `agc` around a
chain is exempt as the chain is, and an `agc` around one stage is held to 512 bytes for the
two together. `holds_view` follows the weighting's the same way.

A stage that names a `design_type` is "constructible from one" (CAT-STAGE-014). The
unweighted stage is. The weighted stage is constructible from its design and its weighting
and from no less, and would be the first stage for which that sentence is false as it is
written: D-C.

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

These are the numbers section 5 measures. The first design's microphone weighted its
detector with a high-pass; the audit showed that the rumble it kept out of the level was
still in the audio and was raised 19 dB, so the microphone's high-pass is now a stage ahead
of the `agc`, in the audio, and the stage is unweighted. A detector-only filter is for a
caller whose audio must keep what the level should not see. The example that ships pins its
own numbers and the guide's page says where each came from.

## 4. The method, frame by frame

Levels are in nepers, the natural logarithm of an amplitude, as the other dynamics stages'
are (`dynamics_design.h`). A mean square is in units of full scale squared; its level is
half its logarithm.

The state is four values of S: the envelope `q`, the mean square `m`, the gain `g` in
nepers, and the gain's carry `e`. For each frame, in this order, with `x` the input frame,
`w` the weighted frame (section 7; `x` itself when unweighted) and `n` the design's numbers:

```text
1.  p = sum over c of n.weights[c] * (w[c] * w[c])        the frame's power, in S, c ascending
2.  if p is not finite: go to 5                            the frame is not read
3.  q = q + n.gate_step * (p - q)                          the envelope, a fast mean square
    if q < 2^-64: q = 0
4.  if q >= n.gate:                                        the frame is read
        m = m + n.mean_step * (p - m)                      the mean square of the frames read
        if m < 2^-64: m = 0
        L = 0.5 * log(max(m, 2^-64))                       its level, nepers
        d = clamp(n.target - L, n.min_gain, n.max_gain)    the gain asked for
        c = (d < g) ? n.attack_step : n.release_step
        y = c * (d - g) - e                                the step, less what the last one left over
        t = clamp(g + y, min(g, d), max(g, d))             toward d, never past it
        e = (t - g) - y                                    what this one left over
        g = t
        if |g| < 2^-64: g = 0
        if |e| < 2^-64: e = 0
5.  out[c] = x[c] * exp(g)   for each c
```

What each step fixes, and why:

- **1. The channels' powers add**, each weighed, as BS.1770-4's equation 2 adds them. The
  target and the gate are levels of that sum: one signal in two channels is read 3.01 dB
  above the same signal in one, so a stereo stage with the mono stage's numbers settles
  each channel 3.01 dB lower and its gate sits 3.01 dB lower against each channel. A caller
  who wants the mean of the channels gives each a weight of 1 / Ch, weighted or not.
- **2. A frame whose power is a NaN or infinite is not read at all.** Nothing of the
  detector or the gain moves; each sample is still multiplied by the gain. In the first
  design such a frame froze the mean and the gain went on moving toward what the frozen
  mean asked for (the audit's finding 6). A `float` sample above about 1.8e19 has an
  infinite square and is such a frame.
- **3. The envelope** is a one-pole mean of the power with a short time constant,
  `gate_frames`: about 10 ms. It answers one question, whether there is signal now. Below
  2^-64 (-192.7 dB as a power, the family's `k_dynamics_rest`) it is 0, so after silence it
  rests exactly and no subnormal is held, whatever the host flushes.
- **4. The gated measurement.** A frame is *read* when the envelope is at or above the
  gate. Only a frame that is read moves the mean and the gain. So the mean `m` is the mean
  square of the signal while it is present: across a pause it keeps the value the passage
  left, and at the next onset the level is already right. This is the principle of ITU-T
  P.56's active speech level (its clause 5.1: power integrated "over the aggregate of time
  during which the speech in question is present") and of BS.1770-4's gate, which leaves
  quiet blocks out of its mean. What is this stage's own is in section 14.

  The gate is compared as a mean square, `n.gate` = 10^((gate_db - reference_db) / 10).
  `n.target` is (target_db - reference_db) in nepers. The gate must be above 0, and silence
  has an envelope of exactly 0, so digital silence is never read, whatever the gate.

  The mean is the compressor paper's RMS detector (its equation 10) and, with K-weighting
  and 19200 frames at 48 kHz, BS.1771-1's momentary loudness (its Annex 2: equation 2 of
  BS.1770 through a first-order low-pass of 400 ms before the logarithm). A step is
  -expm1(-1 / tau), tau in frames, made in double: the paper's 1 - alpha (its equation 7),
  tau the time to 1 - 1/e of a step. That 1 - 1/e is of the power: the level is 2.0 dB short
  of a step at one time constant. A time of 0 makes a step of 1, which is instant.

  The gain asked for, `d`, is the line of slope -1 through the target, stopped at the two
  limits.

  The smoothing of `g` toward `d` is the paper's smooth branching form (its equation 16):
  one step when the gain falls, another when it rises. The paper's reason for branching is
  ours: it "produces the intended release time constant", where the decoupled form's
  measured release is about the sum of the two. The paper's caveat applies: where the gain
  asked for crosses the gain, the slope of the gain changes at once.

  It is written `g + c * (d - g)`, with the complement alone, so the gain cannot pass `d`
  by a coefficient and its complement being rounded apart (finding 5's second half). And it
  carries its rounding: `y`, `t` and `e` are Kahan's compensated sum (1965), which adds to
  `g` in each frame what the frames before could not. Without it a `float` gain stops as
  soon as its step is under half an ulp of itself, 0.10 dB short at a release of 96000
  frames and 3.0 dB short at 2.88 million; with it the gain arrives. The clamp keeps each
  step between where the gain was and `d`, so the carry can never take the gain past `d` or
  the wrong way, and a gain that has arrived stays: there is no cycle. This is D-A.

  Below 2^-64 in magnitude the gain and the carry are 0, the family's rule again.
- **5. One gain for every channel.** At `g = 0` the gain is `exp(0)`, exactly 1, and the
  output is the input bit for bit. A frame's gain includes that frame's own power when the
  frame is read: latency is exactly 0.

Two things the first design said that this one does not. The gain does not "hold below a
level" as a rule of its own: it holds because a frame that is not read moves nothing. And
there is no hold time (the first design's O3): the audit measured that a hold-off timer did
not help the first method, and this one needs none (section 5, "a pause").

Two smoothers stand in series, the mean in the linear domain ahead of the gain computer and
the gain's own in the log domain after it. The paper prefers one detector, in the log domain
after the gain computer, and says of one ahead of it that the attack lags. Here the lag is
wanted: the level is a loudness, not a peak, and the first smoother is what makes it one.
The time the output takes to answer a step is neither time constant alone, and section 5
measures it.

A steady tone: the mean of a sine's square ripples at twice its frequency, and because the
gain falls faster than it rises the ripple biases the settled gain down. The bias is
measured for the example's times over tones from 50 Hz and stated on the card. A signal of
constant power (a square wave, DC) has none and pins the static line exactly.

## 5. What it does, by the model

`docs/sketches/agc/model.cpp` is section 4 in double, one channel, unweighted, at 48 kHz.
Every number in this section is from `docs/sketches/agc/measure.sh` (`model.txt` beside it
is what it printed), the section's name in brackets. The signals are synthetic and nothing
was listened to. The microphone's numbers are section 3's: target -20 dB, limits +24 and
-12 dB, gate -50 dB, integration 9600 frames, gate time 480, attack 12000, release 150000.

**A pause** `[pause]`. A passage for 60 s, then 10 s of noise at -60 dB. The gain's rise:

| Passage | The first design's gate | This method |
|---:|---:|---:|
| -10 dB | +9.68 dB | +0.030 dB |
| -20 dB | +5.61 dB | +0.017 dB |
| -30 dB | +2.49 dB | +0.008 dB |
| -40 dB | +0.46 dB | +0.002 dB |

What is left is the gain's movement while the envelope falls to the gate. It grows with the
envelope's time: 0.004 dB at 5 ms, 0.017 at 10 ms, 0.067 at 20 ms, 0.41 at 50 ms `[gate]`.

**Speech** `[speech]`. Speech-like bursts for 120 s over room noise at -56 dB, the last 90 s
measured. The syllables' level at the output, and how far the gain moves within a sentence:

| Talker | Syllables out | Movement within a sentence | Rise across a pause |
|---:|---:|---:|---:|
| -12 dB | -20.54 dB | 0.30 dB | 0.00 dB |
| -26 dB | -20.73 dB | 0.24 dB | 0.00 dB |
| -40 dB | -21.53 dB | 0.13 dB | 0.00 dB |

With the first design's method and numbers the same three talkers moved 5.19, 2.58 and
0.82 dB within a sentence and rose up to 3.67 dB in a pause.

**The gate's window** `[speech]`. The gate is fixed at -50 dB. As the talker falls toward
it (noise at -66 dB), the syllables come out at -21.35 dB for a talker at -36, -21.66 at
-40, -22.08 at -44, -24.06 at -48 and -28.42 at -52: a talker less than about 10 dB above
the gate is under-leveled, because only its peaks are read. As the noise rises toward it
(talker at -26 dB), nothing changes until the noise is 2 dB under the gate (-20.66 dB out,
0.00 dB of rise in a pause); with the noise at the gate the gain rises 2.73 dB in a pause on
average, and 4 dB above it 6.20 dB. So the gate belongs at least 2 dB above the room and at
least 10 dB below the quietest talker to be served, and a room within 12 dB of that talker
has no such place. That is the limit of a fixed gate; G.169's noise tests B and C, with
noise at the level of speech, are not met by any test of level.

**A fluctuating signal** `[bias]`. Noise at -30 dB, against the -20 dB target: steady, it
settles at -20.04 dB; fully modulated at 1 Hz, at -21.97; at 2 Hz, -21.54; at 4 Hz, -20.99;
at 8 Hz, -20.36. The gain falls 12.5 times faster than it rises, so it rides the peaks of
the level. With the first design's times the same four settle at -22.67 to -21.54.

**A programme** `[materials]`. Four materials fed at one loudness (BS.1770-4's gating over
a plain mean square, -30 dB) to the programme's numbers of section 3, target -23 dB. The
output's loudness less the target, by attack and release:

| Attack | Release | Steady noise | Dialogue | Music | Effects | Spread |
|---:|---:|---:|---:|---:|---:|---:|
| 0.1 s | 2 s | -0.03 dB | -1.63 | -0.64 | -2.00 | 1.97 |
| 0.5 s | 3 s | -0.02 | -1.52 | -0.44 | -1.78 | 1.76 |
| 1 s | 3 s | -0.01 | -1.42 | -0.26 | -1.58 | 1.57 |
| 3 s | 3 s | -0.00 | -1.25 | +0.13 | -1.20 | 1.39 |
| 10 s | 10 s | -0.00 | -1.29 | +0.21 | -1.97 | 2.18 |

The audit measured the first design at 3.6 LU of spread over its four materials. No choice
of times removes it: a leveler's gain is the mean of what each moment asks for, and a
loudness is the level of the mean power. This is what "leveled toward a loudness, with its
offsets stated" means, and the card carries the row the example uses.

**An onset** `[onset]`. Noise settled at -46 dB, the gain at +24 dB, then a step up. To
-26 dB the output is 18.0 dB over the target at the onset, within 3 dB after 564 ms and
within 1 dB after 857 ms. To -6 dB it is 38.0 dB over, 18 dB above full scale, within 3 dB
after 918 ms. The overshoot is the gain held less the gain asked for, at most `max_gain_db`
less `min_gain_db`; the time is the integration and the attack together `[times]`:

| Integration | Attack | Syllables out | Movement within a sentence | Onset within 3 dB after |
|---:|---:|---:|---:|---:|
| 50 ms | 100 ms | -22.13 dB | 0.60 dB | 208 ms |
| 100 ms | 250 ms | -21.17 | 0.42 | 501 ms |
| 200 ms | 250 ms | -20.72 | 0.24 | 564 ms |
| 400 ms | 500 ms | -20.34 | 0.12 | 1121 ms |

(Release 144000 frames; the full grid is in `model.txt`.) Faster times shorten the onset
and make the stage a compressor at the rate of syllables; slower ones level better and
leave an onset over for a second. The example takes the third row. A smaller `max_gain_db`
is the other lever: it bounds the overshoot itself.

**From rest** `[onset]`. From reset the gain is unity. A talker at -36 dB is within 3 dB of
the target after 5.2 s and within 1 dB after 8.5 s; at -44 dB, 6.5 s and 10.0 s. This is
D-D.

**The rate of rise** `[rise]`. From the least gain to the most, the largest rise in any one
second is 7.80 dB; the release alone bounds it at 9.86 dB, (24 + 12) x (1 - exp(-48000 /
150000)). G.169's clause 7.1.2 asks for no more than 10 dB in a second, which a 36 dB range
meets from a release of 3.07 s.

**A frame not read** `[unread]`. After 40 s of NaN frames the mean and the gain have the
bits they had.

**The gain in `float`** `[stall]`. The worst distance from the gain asked for after 60 time
constants, over moves between -12 and +24 dB:

| Release, frames | At 48 kHz | `a*g + c*d` | `g + c*(d - g)` | Compensated, as step 4 |
|---:|---:|---:|---:|---:|
| 4800 | 0.1 s | 0.008 dB | 0.005 dB | 0.000000 dB |
| 96000 | 2 s | 0.077 | 0.099 | 0.000000 |
| 480000 | 10 s | 0.672 | 0.497 | 0.000000 |
| 2880000 | 60 s | 3.733 | 2.982 | 0.000000 |

**Settled** `[settle]`. Steps 3 and 4 in `float` and in `double` on a constant power for 60
release times. In `double` the gain is within 1e-9 dB of the gain asked for. In `float` it
is 0.0024 dB from it at an integration of 9600 frames, 0.0049 at 19200 and 0.067 at
262,144, which is the mean's own rounding (section 6), not the gain's. In both, the next
thousand frames leave the gain's and the mean's bits as they were.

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
`dynamics_one_pole` already returns; the coefficient itself is not kept, since step 4 does
not use it.

The designer is compiled, in double, beside its siblings in `src/dynamics_design.cpp`,
where the one-pole and the level checks it shares are: `detail::agc_scalars_of(const
agc_spec&)` returns the eight scalars or a status, and the header's `make()` rounds them and
the weights to S and then checks, in S, what rounding can break. The channel count stays out
of the compiled code.

`make()` returns:

| Status | For |
|---|---|
| `invalid_argument` | a NaN anywhere; an infinite target, gate, reference or gain limit; `max_gain_db` below 0 or `min_gain_db` above 0; a time that is negative or infinite; a weight that is negative or not finite; every weight 0 |
| `out_of_range` | target less reference, gate less reference, or a gain limit beyond 200 dB in magnitude, a difference that is not finite included; a weight that is infinite or every weight 0 once rounded to S; a step that is 0 once rounded to S |
| `out_of_range`, `float` only | `integration_frames` or `gate_frames` above 2^18 (262,144), where a `float` mean may stop more than 0.07 dB short of a constant power (below) |

Each bound itself is accepted. The limits straddle 0 dB because the gain rests at unity
(D-D): a design whose limits excluded unity would start outside them.

`from_table(numbers)` checks, in S, what the struct's comments say (finite; the gate above
0; the limits on their sides of 0; each step in (0, 1]; the weights not negative and not all
0) and reaches `check::table_rejected`, or does not initialise a constant, as the family's
do. The 200 dB range and the `float` bound on the two times are `make()`'s alone: a table
is its author's.

The `float` mean. The mean's step is not compensated: it is taken on every frame read, a
real signal's power differs from the mean in every frame, and its rounding then averages
out. On a constant power it does stall, within 2.6e-7 dB x `integration_frames` of the
power (4.34 x 2^-24 x tau): 0.0025 dB at the microphone's 9600 frames, 0.005 dB at the
programme's 19200, and 0.07 dB at the 2^18 that `make()` stops at. The model's `[settle]`
measures 0.0024, 0.0049 and 0.067 dB. The card states the bound and the battery pins it with
a square wave.

## 7. The weighting

`Weighting` is `unweighted`, or a type that meets all of these, each a `static_assert` with
its own message and its own compile-fail case:

| Asked of it | Why |
|---|---|
| its own type, not const or volatile (`detail::held_t`) | it is held and can be assigned, as `named`, `steady` and `parallel` hold theirs |
| a stage: `is_stage<Weighting>`, asked before any trait is read | it is run through the stage contract, and a non-stage's traits fire their own assertions first |
| its input port is `detector_port` | it reads the detector's copy of the input |
| its output port is `detector_port` | the level is taken of what it writes |
| its ratio is 1:1 | every frame in has a weighted frame |
| it is frame-synchronous | the weighted frame arrives in the same call |

`detector_port` is `port<S, Ch>` in `float` and `double`. In fixed point it is `port<q4_27,
Ch>` whatever S is (section 9), so there a weighting is written `biquad<q4_27, Ch, 2>`.

Nothing is asked of its latency or its tail. A recursive filter, whose latency is not exact
and which `parallel` therefore cannot align by type, is as good here as any: its delay
moves the level, which is slow, and never the audio. It need not run in place: it is run
from the input into the workspace.

```cpp
// detail::agc_detector<S, Ch, Weighting, Block>, with a weighting
struct state {
    level_type envelope;                               ///< q
    level_type mean;                                   ///< m
    level_type gain;                                   ///< g, nepers
    level_type carry;                                  ///< e
    typename stage_traits<Weighting>::state weighting;
};

struct workspace {
    std::array<detector_value, Block * Ch>      weighted; ///< the detector's copy of a block
    typename stage_traits<Weighting>::workspace inner;    ///< the weighting's own
};
```

The unweighted detector is the other partial specialisation: the four values, no weighting
state, `no_workspace`, no copy, no member for a weighting.

`run` takes a call in pieces of at most `Block` frames, as `inject` and `planar_section`
do: the weighting is run over the piece from `in` into `ws.weighted`, and is checked at the
audit level to have written as many frames as it read; then the frames of the piece go
through section 4. In place, `out` is `in`: the piece's weighted copy is complete before
any of its frames is written, so the weighting never reads a frame the gain has touched.
The output is the same bits for any `Block` and any division into calls, because the
weighting's is (it is a stage) and section 4 is frame by frame.

`reset` zeroes the four values and brings the weighting's state to rest through
`stage_traits<Weighting>::reset`. The stage writes `reset` and does not declare
`rests_at_zero`, since the weighting may not rest at zero.

`weighting()` gives the stage's own weighting, to change between calls with its own
`set_design()`. What the weighting's state does under a new design is that stage's promise,
not this one's.

A weighting that a NaN poisons (any recursive filter) writes NaN from then on: every later
frame is not read, and the gain holds where it was until `reset`.

## 8. The contract's numbers

The card, in the pilot's form (no `Method` or `Rationale` row, no decision named by number):

| Contract | |
|---|---|
| Ports | `port<S, Ch>` in and out |
| Ratio | 1:1, in place, input group 1 |
| Configured | an `agc_design<S, Ch>` and the weighting, by value; `set_design()` and `weighting()` between calls |
| State | the envelope, the mean square, the gain and its carry, and the weighting's state; at rest all four 0 (the gain unity), by `reset` |
| Workspace | `Block` frames of the detector's copy and the weighting's own; none when unweighted |
| Arithmetic | in S, with the runtime's `log` and `exp` for S: one `log` for a frame that is read, one `exp` a frame; the sums stay in `float` in the `float` stage, as `compressor`'s do |
| Latency | exactly 0: a frame's gain includes that frame's power |
| Tail | 0 frames: silence in is silence out, and silence is not read |
| Formats | `float` and `double`; q15, q31 and Q4.27 in the third pull request |
| Contraction | pinned with it off, as the family is |
| Limits | the seven below |

The limits, one list, the same in PLAN.md 3.5, on the card and as the requirements of kind
Limit (section 10):

1. The gate tests level and is fixed. Noise at or above it is leveled as any signal; a
   signal within 10 dB above it is under-leveled.
2. A signal whose level fluctuates settles under the target, by an amount that depends on
   the material. The stage levels toward a loudness and does not normalize to one.
3. Nothing looks ahead. An onset is over the target by the gain held less the gain asked
   for, up to the distance between the limits, for the time the integration and the attack
   take.
4. The channels' powers add. The target and the gate are levels of the sum.
5. A frame whose power is not finite is not read, and a weighting it poisons is read again
   only after `reset`.
6. The gain starts at unity and takes seconds to reach a far level.
7. In `float` the mean stops within 2.6e-7 dB x `integration_frames` of a constant power.

`set_design()` applies from the next call to the state as it stands. The limits bound where
the gain goes, not where it is: a gain outside a new design's limits moves inside them by
its attack or release over the frames that are read, and holds over those that are not.

The compiler: the carry is ordinary floating-point arithmetic, which a compiler told that
it may reassociate (`-ffast-math`, `/fp:fast`) may remove. The stage's contract is pinned
as the battery is built, with contraction off and no such option; under one the gain's
arrival falls back to the plain form's (section 5, `[stall]`).

## 9. Fixed point (the third pull request)

Decided now, because the first pull request's types depend on it:

- **The detector's copy is Q4.27**, whatever S is: a q15 sample shifted left 12, a q31
  sample shifted right 4 and rounded, a Q4.27 sample as it is. `Weighting` is a stage over
  `port<q4_27, Ch>`. Four bits of headroom hold K-weighting's shelf, which a copy in S did
  not (the audit measured a full-scale 10 kHz sine under-read by 2.5 dB in q31), and
  K-weighting can be made in Q4.27 at every rate, which it cannot in q15:

  ```text
  g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Iinclude -Ibuild/generated/include \
      docs/sketches/agc/k_weighting_formats.cpp build/libcatenae.a
  k_weighting_design at  32000 Hz: q15 made, q31 made, q4_27 made
  k_weighting_design at  44100 Hz: q15 refused, q31 made, q4_27 made
  k_weighting_design at  48000 Hz: q15 refused, q31 made, q4_27 made
  k_weighting_design at  96000 Hz: q15 refused, q31 made, q4_27 made
  ```

  (8, 16, 88.2 and 192 kHz are in its output too: q15 is made up to 32 kHz and refused
  from 44.1 kHz, the other two are made at all eight.)
- **In the first pull request a fixed-point `agc` does not compile**: `agc<S, ...>` and
  `agc_design<S, Ch>` assert that S is `float` or `double`, with one message and one
  compile-fail case, and no fixed-point numbers type exists yet. The first design had the
  fixed-point stage meet the contract and not run, which fixed an `agc_numbers<int32_t, Ch>`
  that the integer arithmetic then contradicted (finding 16).

Not decided here: the integer equations. They are new numeric design, and the first
design's were wrong in four places the audit measured. They are designed with a model
beside this one's and audited before the third pull request is built, and they start from
what that audit found:

| Finding | What the integer design must do |
|---|---|
| 12 | Keep the mean with enough bits below the power's that a floored one-pole's dead band is far under the gate at any integration time `make()` accepts. The reviewer's left-justified mean followed the double stage within 0.018 dB in all three formats. |
| 14 | Carry the gain's remainder, the integer form of step 4's carry, so a rising gain arrives as a falling one does. A floored step stopped 1.0 dB short at a release of 2.88 million frames. |
| 15 | Size the power's sum from the widths: a 62-bit square times a Q2.14 weight is 78 bits. |
| 17 | Give a mean of 0 the family's -32 bits and never pass 0 to `log2_q8_24`. |
| 16 | Name the statuses fixed point adds: a `max_gain_db` of 4 bits (+24.08 dB) or more, which Q4.27 cannot apply; a weight of 4 or more, or one that rounds to 0; a gate below the mean's resolution. |

The gain is applied as the family applies one: g in bits as Q8.24, `exp2_q4_27(g)`,
`apply_q4_27`, one rounding a sample, saturated, and at g = 0 the input bit for bit.

## 10. The requirements, as drafted

`requirements/agc.sdoc`, in the form `gain.sdoc` and `handoff.sdoc` have: each a UID, a
TITLE, a KIND, a WHEN and a THEN that can be read without this document, one promise each,
cited by `// @relation(CAT-AGC-nnn, scope=function)`. A bound marked † is the model's, in
double; the first pull request replaces it with the number its own battery prints in
`float` and in `double`, and a bound marked ‡ has no number until that battery has run.

| UID | Title | Kind | WHEN | THEN |
|---|---|---|---|---|
| CAT-AGC-001 | A frame's power | Promise | A frame is taken. | Its power p is the sum over the channels, in order, of weight[c] x w[c] x w[c], w the weighted frame, or the input frame when there is no weighting, accumulated in S. |
| CAT-AGC-002 | The envelope | Promise | A frame's power is finite. | The envelope q becomes q + gate_step x (p - q), gate_step = -expm1(-1 / gate_frames); under 2^-64 it is 0. |
| CAT-AGC-003 | A frame is read | Promise | A frame's power is finite and the envelope after it is at or above the gate, 10^((gate_db - reference_db) / 10) as a mean square. | The frame is read: the mean and the gain take the steps of 004 to 006. At the gate exactly it is read. |
| CAT-AGC-004 | The mean | Promise | A frame is read. | The mean m becomes m + mean_step x (p - m), under 2^-64 it is 0, and the level L is half the natural logarithm of the larger of m and 2^-64. |
| CAT-AGC-005 | The gain asked for | Promise | A frame is read. | d is (target_db - reference_db) in nepers less L, no more than max_gain and no less than min_gain. |
| CAT-AGC-006 | The gain's step | Promise | A frame is read. | With c the attack's step when d < g and the release's otherwise: y = c x (d - g) - e; g becomes g + y, kept between g and d; e becomes what was added less y. Under 2^-64 in magnitude each is 0. The gain moves toward d or not at all, and never past it. |
| CAT-AGC-007 | A frame that is not read | Promise | A frame's envelope is below the gate, or its power is not finite. | The mean, the gain and the carry keep their bits. When the power is not finite the envelope keeps its bits too. |
| CAT-AGC-008 | The output | Promise | A frame is taken, read or not. | Each of its samples is multiplied by exp(g), g as the frame's own steps left it, every channel by the same value. |
| CAT-AGC-009 | Unity | Promise | The gain is 0 nepers. | The output is the input bit for bit. |
| CAT-AGC-010 | Any division into calls | Promise | One input is cut into calls of any sizes, 0 included, at any `Block`, in place or not, with a weighting or without. | The output is the same bits. |
| CAT-AGC-011 | Silence | Promise | Silence follows any input. | The output is silence at once; no frame of it is read; the envelope reaches exactly 0 in finite time; the mean and the gain keep the bits the last frame read left. |
| CAT-AGC-012 | Rest | Promise | `reset` has run over any bytes. | The envelope, the mean, the gain and the carry are 0, the weighting's state is its own reset's, and the first frame's gain starts from unity. |
| CAT-AGC-013 | Settled | Promise | A signal of constant power P, at least 1 dB above the gate, has run for 60 release times in `double`. | The gain is within 1e-9 dB † of the gain asked for of P, clamp(target - L(P), min, max), and each later frame leaves the gain's and the mean's bits unchanged. |
| CAT-AGC-014 | Settled in `float` | Promise | The same in `float`, at an integration time of T frames. | The gain is within 2.6e-7 x T dB † of that gain, and each later frame leaves the gain's and the mean's bits unchanged. |
| CAT-AGC-015 | The times | Promise | With an integration time of 0, the gain asked for steps from one constant to another. | After `attack_frames` frames of a fall, or `release_frames` of a rise, the gain has covered 1 - 1/e of the distance, within 0.1% †. A time of 0 covers it in one frame. |
| CAT-AGC-016 | The rate of rise | Promise | The gain is within its design's limits. | Over any R frames it rises by no more than (max_gain_db - min_gain_db) x (1 - exp(-R / release_frames)), within 1e-6 dB †: 9.86 dB in a second for limits of +24 and -12 dB and a release of 150000 frames at 48 kHz. |
| CAT-AGC-017 | The weighting is the detector's alone | Promise | The stage has a weighting. | The level is taken of what a stage of the weighting's configuration writes, from its own reset, over the input; the output is the input times the gain, with nothing of the weighting's response or delay in it. |
| CAT-AGC-018 | A design set between calls | Promise | `set_design()` is called between calls. | The next call runs the new design over the state as it stands. |
| CAT-AGC-019 | A gain outside new limits | Promise | A design is set whose limits exclude the gain as it stands. | The gain moves inside them by the attack or the release over the frames that are read, and holds over those that are not. |
| CAT-AGC-020 | `float` beside `double` | Promise | The `float` stage and the `double` one read the same input, none of whose passages rests within 0.1 dB of the gate. | Their gains agree within ‡ dB on every frame. |
| CAT-AGC-021 | A steady programme at its target | Promise | The weighting is the K-weighting sections, the weights BS.1770-4's, the reference -0.691 dB, the input a 997 Hz tone at or above the gate. | The momentary loudness `loudness_meter` reads on the output is the target within 0.05 LU †. |
| CAT-AGC-022 | The audit level | Promise | The build checks at the audit level. | `run` checks that `out` holds as many values as `in` (`check::index_out_of_range`), that the two are one buffer or do not overlap (`check::buffers_overlap`), and that the weighting wrote as many frames as it read (`check::invariant`). |
| CAT-AGC-023 | What it holds | Promise | The stage's types are measured. | Unweighted in `float` with two channels: 40 bytes of configuration, 16 of state, no workspace. A weighting adds its own configuration and state, and to the workspace `Block` x `Ch` samples and its own, and nothing else. |
| CAT-AGC-024 | The weighting's own type | Promise | `Weighting` is const or volatile. | The type does not compile, with `detail::held_t`'s message. |
| CAT-AGC-025 | A weighting is a stage | Promise | `Weighting` is neither `unweighted` nor a stage. | The type does not compile, with the stage's own message, and no assertion of the traits fires before it. |
| CAT-AGC-026 | The weighting's ports | Promise | `Weighting`'s input port, or its output port, is not the stage's `detector_port`. | The type does not compile, with a message for each. |
| CAT-AGC-027 | The weighting's frames | Promise | `Weighting`'s ratio is not 1:1, or it is not frame-synchronous. | The type does not compile, with a message for each. |
| CAT-AGC-028 | Channels and block | Promise | `Ch` is 0, or `Block` is 0. | The type does not compile, with a message for each. |
| CAT-AGC-029 | Each form's own `make()` | Promise | `make()` is called without a weighting on a stage that has one, or with one on a stage that has none. | The call does not compile, with a message that names the form to write. |
| CAT-AGC-030 | Fixed point, until it runs | Promise | S is q15, q31 or Q4.27. | `agc` and `agc_design` do not compile, with one message. (Removed by the third pull request.) |
| CAT-AGC-031 | What the stage passes on | Promise | The stage's traits are read. | `holds_view` and `is_chain` are the weighting's, and false when unweighted. |
| CAT-AGC-032 | Noise above the gate | Limit | Noise of steady power at or above the gate, and no other signal. | It is brought to the target as any signal is. |
| CAT-AGC-033 | Near the gate | Limit | Speech-like bursts whose level is less than 10 dB above the gate. | They settle under the target by more than they would further above it: 4.1 dB under at 2 dB above the gate, against 1.4 dB at 14 dB above †. |
| CAT-AGC-034 | A fluctuating signal | Limit | Noise fully modulated at 1 to 8 Hz, at the example's times. | It settles under the target, by 2.0 dB at 1 Hz and 0.4 dB at 8 Hz †. |
| CAT-AGC-035 | An onset | Limit | The level steps up while the gain is held above the gain the new level asks for. | The output is over the target by the difference at the first frame, at most the distance between the limits, and within 3 dB after ‡ frames at the example's times (564 ms by the model). |
| CAT-AGC-036 | The channels' powers add | Limit | One signal is fed to both channels of a stereo stage and to a mono stage of the same numbers. | The stereo stage's gain settles 3.01 dB lower, within 0.01 dB †. |
| CAT-AGC-037 | A frame that is not finite | Limit | A frame holds a NaN or an infinity, or a `float` sample whose square is infinite. | Its samples are multiplied by the gain and nothing else moves. With a weighting whose state it poisons, no later frame is read until `reset`. |
| CAT-AGC-038 | From rest | Limit | From reset, a steady signal that asks for the most gain. | The gain starts at unity and is within 3 dB of the gain asked for only after ‡ frames at the example's times (6.5 s by the model for a talker at -44 dB). |
| CAT-AGC-DESIGN-001 | The numbers of a spec | Promise | `make()` is given a spec and weights it accepts. | The numbers are: target and the limits in nepers, the reference taken off the target; the gate less the reference as a mean square; each step -expm1(-1 / frames), 1 for a time of 0; the weights; each rounded once to S. |
| CAT-AGC-DESIGN-002 | What is not a design | Promise | `make()` is given a NaN; an infinite target, gate, reference or limit; a `max_gain_db` below 0 or a `min_gain_db` above 0; a negative or infinite time; a negative or non-finite weight; or weights all 0. | It returns `invalid_argument`. |
| CAT-AGC-DESIGN-003 | What is out of range | Promise | `make()` is given a target less reference, a gate less reference or a limit beyond 200 dB in magnitude; a weight that is infinite, or weights all 0, once rounded to S; or a step that rounds to 0 in S. | It returns `out_of_range`, and accepts each bound itself. |
| CAT-AGC-DESIGN-004 | The `float` mean's times | Promise | `agc_design<float, Ch>::make()` is given an integration or gate time above 2^18 frames. | It returns `out_of_range`; 2^18 is accepted; `double` accepts both. |
| CAT-AGC-DESIGN-005 | A table that is a design's | Promise | `from_table()` is given a design's own numbers. | The design it returns has the same bits. |
| CAT-AGC-DESIGN-006 | A table that is not | Promise | `from_table()` is given numbers that are not finite, a gate not above 0, a limit on the wrong side of 0, a step outside (0, 1], a negative weight or weights all 0. | A constant is not initialised; at run time it reaches `check::table_rejected`. |

`tests/test_designs.cpp`'s rows for the spec and the stage cite CAT-STAGE-014, 015 and 017,
as its siblings' do.

The fixed-point requirements are written with the third pull request and take the next
numbers; CAT-AGC-030 is withdrawn there.

## 11. The battery

`tests/test_agc.cpp` and `tests/test_agc_design.cpp`, typed over `float` and `double`, in
an image of their own, `catenae_tests_agc`: `catenae_tests` passed the M55's 2 MB of code at
the audit level by 900 bytes, and the analyzers were moved out of it for room. The reference
is a model written again in the test from the requirements' own equations, as
`reference_compressor` is, not a call into the stage. Every test cites at least one
requirement, and every requirement is cited.

Times. The rows that pin equations use short times (an integration of 96 frames, a gate
time of 16, an attack of 192, a release of 1920), so they run in thousands of frames on
every leg. The rows that pin the example's numbers need its times and up to a few million
frames; they are the hosted legs' (`#ifndef CATENAE_TEST_EMULATED`), as the converters' long
rows are, since `compressor`'s per-frame cost on the soft-float M4 is about 3,560
instructions.

| Test | Pins |
|---|---|
| The stage is its equations: bursts at several levels across the gate, two channels with unequal weights, against the model bit for bit; and the same in place | 001 to 008 |
| The harness's `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`, `chunking_is_bit_exact`, unweighted and with a `biquad` weighting; `Block` of 1, 7 and 64; in place with a weighting | 010, 012 |
| The gate's edge: a constant power whose envelope settles one ulp under the gate, at it and one ulp over; read at it and over, not under | 003 |
| The hold across calls: a passage, then a level under the gate fed in calls of 1, 17 and 4096 frames; the mean's and the gain's bits unchanged throughout | 007, 010 |
| Unity: a design with both limits 0, the output the input's bits | 009 |
| Silence: the output zero at once; the frames until the envelope is exactly 0; the mean's and the gain's bits unchanged after | 011 |
| The static line: square waves from below the least gain's reach to above the most; the settled gain exactly the gain asked for in `double`, within the bound in `float`; the bits still for a thousand frames more | 013, 014 |
| The times, analytically: integration 0, a step of the gain asked for down and up; the gain at `attack_frames` and at `release_frames` against 1 - 1/e; times of 0 | 015 |
| The rate of rise: from the least gain to the most at the example's numbers, the largest rise in any second against the bound | 016 |
| The weighting is the detector's alone: a high-pass weighting and a tone below its cutoff under the gate with it and over the gate without, the gain held and the output the input times it; and the gain against the model fed by a separate `biquad` stage's output, bit for bit; the same with a weighting that does not run in place, a `mix<S, 2, 2>` | 017 |
| A design set between calls; limits narrowed around a held gain, held while not read, then inside | 018, 019 |
| `float` against `double` over the bursts, the worst difference recorded | 020 |
| K-weighted, stereo, -23 LUFS, a 997 Hz tone: the output's momentary loudness by `loudness_meter`; and with the reference left at 0, 0.69 LU off, so the reference is read | 021 |
| K-weighted over five channels with BS.1770-4's weights against the same with every weight 1: the gain differs by what the surrounds' 1.41 gives | 001 |
| The audit level's three checks, each reached | 022 |
| Sizes: the configuration, the state and the workspace, unweighted and with a two-section biquad | 023 |
| The traits passed on, with a `biquad` and with a chain as the weighting | 031 |
| White noise above the gate settles at the target | 032 |
| The speech-like bursts 2 and 14 dB above the gate: where each settles | 033 |
| Modulated noise at 1 and 8 Hz at the example's times: where each settles | 034 |
| An onset of 20 dB with the gain held at its most: the first frame's output over the target, and the frames to within 3 dB | 035 |
| One signal in two channels against one | 036 |
| A NaN, an infinity and a `float` 1e20 in a frame: passed times the gain, nothing moved; with a `biquad` weighting, nothing read until reset | 037 |
| From reset at the example's times: the frames to within 3 dB of the gain asked for | 038 |
| `test_agc_design.cpp`: the numbers of a spec; each rejection, each bound; the `float` times; `from_table` | DESIGN-001 to 006 |
| `tests/test_designs.cpp`: the stage's surface, `agc_spec`'s setters and that it is an aggregate, the stage's `make()` | CAT-STAGE-014, 015, 017 |

Mutations the rows are there to catch, from the audit's list: the weights ignored (the
unequal weights of the first row, and the five-channel row); a weighting reading frames the
gain has written (in place with a weighting); `>` for `>=` at the gate (the edge); the attack
and the release exchanged in stage and model alike (the analytic row); the hold lost across
calls; the reference ignored.

Compile-fail cases, one defect and one `// Expect:` each, each with its control in the
ordinary build:

| Case | Defect | Pins |
|---|---|---|
| `agc_weighting_const.cpp` | `agc<float, 1, const biquad<float, 1>>` | 024 |
| `agc_weighting_not_a_stage.cpp` | `agc<float, 1, int>` | 025 |
| `agc_weighting_input_port.cpp` | a weighting of two channels on a stage of one | 026 |
| `agc_weighting_output_port.cpp` | `mix<float, 1, 2>` as the weighting | 026 |
| `agc_weighting_ratio.cpp` | `up2` as the weighting | 027 |
| `agc_weighting_blocks.cpp` | `fft_fir`, 1:1 and not frame-synchronous | 027 |
| `agc_channels_zero.cpp` | `agc<float, 0>` | 028 |
| `agc_block_zero.cpp` | `agc<float, 1, unweighted, 0>` | 028 |
| `agc_make_without_weighting.cpp` | `agc<float, 1, biquad<float, 1>>::make(spec)` | 029 |
| `agc_make_with_weighting.cpp` | `agc<float, 1>::make(spec, unweighted{})` | 029 |
| `agc_fixed_point.cpp` | `agc<q31, 1>` | 030 |
| `agc_table_out_of_range.cpp` | a constant from a table with a step of 2 | DESIGN-006 |

## 12. The work, in three pull requests

Each ends with its battery green on every leg, and each changes `PLAN.md` and `CLAUDE.md`
to say what is done.

**First: the design and the stage in `float` and `double`.**

| File | What |
|---|---|
| `include/catenae/agc_design.h` | `agc_spec`, `agc_numbers`, `agc_design` |
| `src/dynamics_design.cpp` | `detail::agc_scalars_of` |
| `include/catenae/agc.h` | `unweighted`, `agc`, its card |
| `include/catenae/catenae.h` | the two headers (`scripts/check_umbrella.py`) |
| `requirements/agc.sdoc` | section 10 |
| `tests/test_agc.cpp`, `tests/test_agc_design.cpp`, `tests/test_designs.cpp`, `tests/compile_fail/agc_*.cpp` and their controls | section 11 |
| `tests/CMakeLists.txt`, `wscript` | the image `catenae_tests_agc` in both builds, the compile-fail cases |
| `docs/contracts/glossary.md` | rows for *weighting*, *leveler*, *envelope* and *read*; *gate* gets the row that tells this sense (a level below which a frame is not read) from the library's others (BS.1770's gating, the expander as a gate, the spectral gate, the harness's gates). The guide's Glossary page prints them |
| `docs/reference.md` | the two headers |
| `README.md` | the stage in its list, within its budget: it is at 1000 of 1000 words (`python3 scripts/check_budgets.py`), so the sentence that names the dynamics stages gains the name and gives up as many words |
| `docs/contracts/stage.md`, `tests/test_designs.cpp` | CAT-STAGE-014's sentence and its trait, if D-C is decided as proposed |
| `PLAN.md`, `CLAUDE.md` | what is done |

**Second: what a reader meets.** In this order, since the page quotes numbers a CI run
measures: the example and the workloads; the run; the records; the page.

| File | What |
|---|---|
| `examples/leveling.h`, `examples/leveling.cpp`, `examples/leveling_tables.h` | the microphone and the programme, each ahead of a `limiter`, their designs as tables |
| `examples/CMakeLists.txt`, `wscript` | the example in both builds |
| `tests/test_agc_design.cpp` | the example's tables are what `make()` makes of its specs |
| `bench/icount/agc_main.cpp`, `bench/icount/dynamics_design_main.cpp` | `agc_f32` (unweighted, two channels), `agc_k_f32` (K-weighted), `callmax_design_agc` |
| `bench/probe/agc_probe.cpp`, `bench/probe/designers_probe.cpp` | the float probe, the stage from tables, so the link-stage gate sees that no image of it links a software double; the designer in the designers' probe. The card's Arithmetic row is checked against its disassembly on the M4F, M33 and M55 and corrected if it is wrong |
| `bench/CMakeLists.txt`, `scripts/ceilings.py`, `bench/ceilings.json`, `bench/baselines.json`, `bench/README.md` | the rows, their numbers copied from the run that measured them |
| `guide/src/leveling.md`, `guide/src/SUMMARY.md` | the page, after Dynamics, written by a spawned agent from the example and the card (D53) |
| `capi/leveling.cpp`, `capi/catenae_manifest.h`, `capi/catenae_c.h`, `capi/exports.txt` | the C ABI's section |
| `notebooks/leveling.ipynb` | the gain over a level's steps, a pause, the materials' offsets, measured through the C ABI |

**Third: q15, q31 and Q4.27.** After its own model and audit (section 9): the integer
arithmetic, its requirements and battery (`tests/test_agc_fixed.cpp`), the example's strip
in q31 from tables, `agc_q31` in the ratchet and the probe set, the guide's Fixed point
page where it lists what runs in integers. It changes the second's example, ratchet file
and probe, so it follows the second.

What becomes of this document: the third pull request removes it and
`docs/sketches/agc/`, and changes PLAN.md's D56 and section 3.5 to point at the card, the
requirements and the guide's page. Until then both are kept, since section 9 is still to be
built from. Section 13's decisions are recorded in D56 as each is made; section 14's
sources go onto the card and the guide's page, each quotation checked against its document
by whoever writes it there. The audits and their responses stay in `docs/audits/`.

## 13. Decisions

### Open, the maintainer's

**D-A. The gain's step in `float`.** In `float` a one-pole written the plain way stops short
of the gain asked for, by about 1 dB for each million frames of release (section 5,
`[stall]`). Three ways out:

- **(a) Carry the rounding**, as step 4 does: Kahan's compensated sum, kept between the gain
  and the gain asked for. One more `float` of state, three more additions and a clamp on a
  frame that is read. No release is refused, and the gain arrives exactly. It depends on
  the compiler not reassociating (section 8). **Proposed, and what this document is written
  with.**
- **(b) Refuse long releases in `float`.** At a bound of 0.1 dB, releases above 96000 frames
  are refused: 2 s at 48 kHz, 1 s at 96 kHz. The example's own release is past it.
- **(c) Keep the gain in `double` in the `float` stage.** It arrives, but on an FPU of single
  precision (M4F, M33) the step runs in software double on every frame, which the link-stage
  gate exists to refuse.

**D-B. Which gate.** Two were modelled, and both end finding 1 (section 5's first table is
the same for both to three decimals):

- **(B) The audit's remedy.** The mean runs on every frame; the gain moves only while the
  smaller of the mean and the envelope is at or above the gate.
- **(C) The gated measurement**, section 4's: a frame under the gate moves neither the mean
  nor the gain.

They differ in what the mean is after a pause. Under B it has fallen toward the room's noise
and must climb back at each sentence, and while it climbs it asks for too much gain; under C
it is where the passage left it. For the talker at -26 dB the gain moves 0.65 dB within a
sentence under B and 0.24 dB under C; the syllables come out at -20.19 dB under B and -20.73
under C (`[speech]`, the rows `proposed B` and `proposed C`). B's level is nearer the target
there because two of its errors cancel, the pauses pulling its mean down and the peaks
pulling its gain down. C is one more step than the audit proposed, and it is the one with a
published principle behind it (P.56's active level, BS.1770's gate). **C is proposed.**

**D-C. A stage that holds a stage, and CAT-STAGE-014.** "A stage ... whose parameters can
change names a `design_type`, is constructible from one". An `agc` with a weighting is
constructible from its design and its weighting. Proposed: the sentence becomes "is
constructible from one, together with the stage it holds where it holds one", and the trait
in `tests/test_designs.cpp` asks for `(design, weighting_type)` of a type that names a
`weighting_type`. The alternatives are a weighted `agc` that names no `design_type`, which
loses `set_design()` for it, and a design that carries the weighting, which makes the
design a template over a stage. This is a contract's sentence and so his.

**D-D. Where the gain rests.** At unity, so the limits straddle 0 dB. G.169's clause 7.1.2
supports it for its own devices: the gain "should ideally be reset to unity gain at the
start of a call", and no initial gain should exceed +4 dB. The cost is section 5's "From
rest": seconds before a far talker is at the target. The alternative is a `rest_gain_db` in
the spec, for a device that should start where it usually settles. **Unity is proposed**,
with the time stated as limit 6; the member can be added later without changing what the
others mean.

### Closed

- **The citations** (the first design's O1 and O2; accepted 2026-12-06). Section 14 is how
  they stand. The first design's O1, which the maintainer had accepted, rested on a reading
  of G.169 that the document does not bear out (finding 7), and is withdrawn.
- **A hold time** (O3). Not needed: under either gate of D-B the gain's rise across a pause
  is 0.00 dB.
- **The detector in q15** (O5; accepted 2026-12-06). Q4.27 in every fixed-point format.
- **An adaptive gate.** G.169's clause 7.2 allows "a fixed or adaptive threshold". This
  design's is fixed, and limit 1 says what that costs. A gate that follows the room is a
  different detector and is not designed here.

## 14. Sources

What each is cited for, and what is this stage's own. The quotations were checked against
the documents' text by the audit's sources reviewer or by the lead; each is checked again
by whoever puts it on the card.

| Source | Cited for | Not claimed |
|---|---|---|
| Giannoulis, Massberg and Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", J. Audio Eng. Soc. 60(6), 2012, pp. 399 to 408 | The mean square (equation 10). A time constant (equation 7). The smoothing of the gain (equation 16, smooth branching) and why branching. A feed-forward line of slope -1 (section 3.1). | Anything about a gate or an AGC: the paper has neither. Its preferred place for a detector is not where the mean stands (section 4). |
| ITU-R BS.1771-1, Annex 2 | The K-weighted detector: BS.1770's equation 2 through a first-order low-pass of 400 ms before the logarithm is its momentary loudness. | That the stage's output has a stated momentary loudness on anything but a steady signal. |
| ITU-R BS.1770-4 | K-weighting, the channels' weights, the -0.691 dB of equation 2, and a gate that leaves quiet blocks out of a mean. | Integrated loudness. The stage's gate is on an envelope frame by frame, not on 400 ms blocks, and has no relative threshold. |
| ITU-T P.56, clause 5.1 and method B | The principle of step 4: a level taken over the time the signal is present, decided by a threshold on an envelope. | Method B itself. Its envelope is two 30 ms one-poles of the rectified signal, its threshold is 15.9 dB under the level it finds and is placed afterwards, and it counts 200 ms after each fall as active. The stage's envelope is one one-pole of the power, its threshold is fixed and the caller's, and it has no hangover: in one the gain would rise. |
| ITU-T G.169 (05/2011) | A maximum gain as a kind of limit and a rate of rise counted over one second (clause 7.1.2); unity at the start (the same clause); "restricted gain or loss" (clause 5.2); its noise test A as the form of the battery's pause row. | Its scope: clause 1 excludes "subscriber-based level control devices", which a microphone's is. Its noise tests B and C, which no test of level meets. Its +15 dB, a network's number. |
| Kahan, "Further remarks on reducing truncation errors", Comm. ACM 8(1), 1965, p. 40 | The compensated sum of step 4 (D-A). | |
| ANSI S3.22, as Moore's review quotes it (Trends in Amplification 12(2), 2008, pp. 103 to 112) | The battery's measure of an onset: the time to within 3 dB after a step up. | The standard itself was not read. |

This stage's own, with no source: continuing the line below a threshold and stopping it at
two limits; gating the gain with the measurement; the minimum gain; the bound of the step
between the gain and the gain asked for.

Read and not used: Archibald's two Texas Instruments white papers (SPRAAL1 and SPRAAJ4,
2008), whose gate is a detector of voice with an estimated noise floor and whose gain
returns toward 0 dB in noise; EBU Tech 3341, whose momentary and short-term windows this
stage's mean is not. Not read: Stone and others, J. Acoust. Soc. Am. 106, 1999, which
Moore reports as a slow AGC with a hold timer; Reiss and McPherson, "Audio Effects" (2014),
ch. 6, which `expander.h` cites for its hold; Zölzer; Lyons.

Where they were read:
<https://joshreiss.github.io/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf>,
<https://www.itu.int/rec/R-REC-BS.1771>, <https://www.itu.int/rec/R-REC-BS.1770>,
<https://www.itu.int/rec/T-REC-P.56>, <https://www.itu.int/rec/T-REC-G.169-201105-I/en>,
<https://www.ti.com/lit/an/spraal1/spraal1.pdf>, <https://www.ti.com/lit/an/spraaj4/spraaj4.pdf>,
<https://pmc.ncbi.nlm.nih.gov/articles/PMC4111434>.
