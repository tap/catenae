<!-- Copyright 2026 Timothy Place -->

# The state-variable filter: its design

This is the design of `svf<S, Ch, Sections>`, the stage of milestone CS, in the detail it is to be
written from. `PLAN.md` says what is decided (D58) and what CS's four pull requests
are; this document says how: every formula, every type, every file, every test, and what the
maintainer chose of it (section 15). Where the two disagree, `PLAN.md` is right and this
document is wrong.

**Revised 2026-12-06, after its audit** (`docs/audits/2026-12-06-svf-design.md`, 53 findings, 18
of them major) and the maintainer's agreement the same day to the ten choices that record left
him (A to J, section 15). The filter's shape and its formulas held and are as they were. What
changed is what was stated of the ideal row and is now stated of the words a stage holds: the
bounds on Q and the check of the words' damping (2.2, 5.2), the tails and the residue (7), the
latency deviation's definition (6), what a moving design does to the states (8.4), and fixed
point, which is now one 64-bit kernel in three formats, saturating, with its acceptance counted
(10). `docs/audits/2026-12-06-svf-design-response.md` says what was done for each finding.

It is a working document. When a pull request lands, what it settled moves to where the library
keeps such things (the cards, the requirements, the contract pages) and this document says so
beside it; when CS is done the document is evidence, as `docs/fit.md` is.

Each number below is the output of `docs/sketches/svf/model.py`, a numpy model of this design that
is not library code, and is quoted with the section of the model that prints it:
`python3 docs/sketches/svf/model.py <section>`. Section 13 lists the eight.

Contents: 1 scope and sources; 2 the filter; 3 the responses; 4 the public surface; 5 the
designer; 6 latency; 7 tails; 8 the ramp; 9 floating point; 10 fixed point; 11 the requirements;
12 the battery; 13 the model; 14 the four pull requests, file by file; 15 what was decided and
what is open; 16 what would stop the work.


## 1. Scope and sources

**In.** A recursive filter of 1, 2 or 4 second-order sections whose design may be replaced while
it runs, the stage moving to the new design over a ramp; ten responses; `float`, `double`, q15,
q31 and Q4.27; its designer; its harness rows, example, C ABI section, notebook and guide chapter.

**Out.** A cutoff that follows a signal (pull request 4, which waits on the control input of
`PLAN.md` section 13). Nonlinear or self-oscillating variants, a one-pole section, odd orders.
Oversampling (the caller's, with `oversample`). A ramp whose law is anything but linear in the
design's own numbers. A Q above 100 or below 1/16.

**Sources.** The filter is Simper's: A. Simper, "Solving the continuous SVF equations using
trapezoidal integration and equivalent currents" (Cytomic, 2013), whose kernel, mixes and names
sections 2 and 3 use; and V. Zavalishin, "The Art of VA Filter Design" (rev. 2.1.2, 2020),
chapters 3 and 4, for the trapezoidal integrator, its transfer function and its behaviour when its
coefficients move. The eight responses that are also the cookbook's are checked against R.
Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients", which
`biquad_design.h` already cites. The Butterworth Qs are Oppenheim and Schafer's (7.2), as
`butterworth_design`'s are. The product whose rounding error is recovered exactly (section 7.1) is
Dekker's: T. J. Dekker, "A floating-point technique for extending the available precision"
(Numerische Mathematik 18, 1971). Nothing else is used.

**From TapTools at `a2b2260`.** Two choices are carried as ideas, not as code, and `NOTICE.md`
records them: how a resonance is spread over two or four sections (section 3.2), and the morph
(section 3.3). The trial's `svf.h` is not ported: its kernel calls `tan` and `pow` on the audio
path, ramps in hertz and decibels, and has no latency or tail. Its findings (T4, T8, T11 and T14
of `trial/README.md`) are what this design answers.


## 2. The filter

### 2.1 One section

A section has five numbers, its *row*: `g`, `k`, and three *mixes* `m0`, `m1`, `m2`; two numbers
derived from them, `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`; and two states a channel, `ic1` and
`ic2`. A frame, input `v0`, output `y`:

```
v3  = v0 - ic2
v1  = a1 ic1 + a2 v3          # the band-pass node
v2  = ic2 + g v1              # the low-pass node
ic1 = 2 v1 - ic1
ic2 = 2 v2 - ic2
y   = m0 v0 + m1 v1 + m2 v2
```

This is the second of Simper's two listings. His first has `v2 = ic2 + a2 ic1 + a3 v3`, with `a3 = g
a2`; the second, `ic2 + g v1` once `v1` is known, is one multiplication fewer and leaves `a1` and
`a2` the only derived numbers. He notes of it that `g` is not bounded as `a2` and `a3` are, which is
what section 10's words and limits answer in fixed point; in `float` the audit found the two forms'
errors within a few dB of each other up to 0.4999 of the rate. Six multiplications, two doublings
and seven additions a frame a section.

`g = tan(pi f)` for a corner at `f` cycles per sample, and `k = 1 / Q`. With `s` the prototype's
frequency variable, `s = (1/g) (z - 1) / (z + 1)`, the nodes are

```
v1 / v0 = s / (s^2 + k s + 1)        v2 / v0 = 1 / (s^2 + k s + 1)
```

so the section is

```
H(s) = (n2 s^2 + n1 s + n0) / (s^2 + k s + 1),   n2 = m0,  n1 = m0 k + m1,  n0 = m0 + m2
```

and as a biquad, with `a0 = 1 + k g + g^2`:

```
b0 = (n2 + n1 g + n0 g^2) / a0     a1' = 2 (g^2 - 1) / a0
b1 = (-2 n2 + 2 n0 g^2) / a0       a2' = (1 - k g + g^2) / a0
b2 = (n2 - n1 g + n0 g^2) / a0
```

The model's kernel is this transfer function to 1.54e-11, the largest difference between the
spectrum of its impulse response and the function over 240 designs (`responses`). The battery
compares the stage with `biquad` through these five.

### 2.2 What the form gives, and what it does not

Four properties decide the design. Each is stated twice: of the row, where it is algebra, and of
the words a stage holds, where it is what the stage does.

1. **The row is stable for every `g > 0`, `k > 0`; the words a stage holds are stable within
   bounds that `make()` checks.** The row's poles are the bilinear images of the roots of
   `s^2 + k s + 1`, in the left half-plane for any `k > 0`. A stage does not run the row: it runs
   `g` with an `a1` and an `a2` that were each rounded, and the determinant of the transition
   those three give is `1 - 2 (1 - a1 - g a2)` (section 7.1), which rounding can put above 1. In
   `float` at 1e-5 of the rate and Q 1000 it does: `a1` rounds to 1 and the filter grows. So the
   design is bounded and checked, not assumed (choice C): `k` is from 1/100 to 16 in every
   format, and `make()` and `from_table()` refuse a design whose words' damping,
   `2 (1 - a1 - g a2)`, is not within an eighth of the row's, `2 k a2` (5.2). Within the bounds
   no `float` design is refused and the words' damping is the row's within 1.6 %, worst at Q 100;
   outside them the check is what stands: of 400 float designs at Q 1000 between 1e-5 and 1e-4 of
   the rate, 102 are not stable, 306 are refused, and none that is not stable is accepted
   (`words`).
2. **The row's gain at DC is exact, whatever `g` rounds to; a `float` stage has a dead band
   beneath it.** Settled on a constant input, `ic1` is constant, so `v1 = ic1` and then `v1 = 0`;
   so `v2 = ic2`, `v3 = 0`, and `v2 = v0`: no cancellation among coefficients, where the direct
   form's `1 + a1 + a2` is `g^2`-small and is what `min_frequency<float>` guards. That is the
   algebra's fixed point. In `float` the integrator's step `g v1` is added to an `ic2` near the
   input's level, and a step below half that level's last bit is lost: about `1e-7 / f` of a
   large DC is the band in which the filter does not move. A step settles well, which is the
   measure kindest to the form: an order-2 Butterworth low-pass in `float` settles within
   0.0007 dB of unity at 1e-3, 2e-4 and 1e-4 of the rate at 0, -40 and -80 dBFS, where the direct
   form at 1e-4 is 1.2, -1.0 and -3.1 dB off. A small signal riding on a large one does not: a
   tone at a quarter of the corner, 80 dB under a DC of 0.5, comes out 0.90 dB low at a corner of
   1e-3, and at 1e-4 it is 0.83 dB low when 60 dB under and gone when 80 dB under (`float`). The
   card states the band with that table. In fixed point the states have 24 to 40 bits below the
   sample's last, and every step the model runs settles on its input exactly (section 10).
3. **A row part way between two rows is a row within the bounds.** `g` and `k` between two
   values inside their bounds are inside them, and a frame of a ramp derives `a1` and `a2` from
   them as a design does. It does not check their damping again: that a frame of a ramp between
   two accepted designs is as well damped as a design rests on the `words` grid, which spans the
   box of `g` and `k` (160 corners by five Qs), and not on a check a frame. (A biquad's
   coefficients part way between two stable sets are stable as well: the stable set of `a1'`,
   `a2'` is a triangle, which is convex. What the row gives over them is the fourth property, and
   values part way that are a corner and a Q part way.)
4. **The states are the integrators' own, and with no input no design can add to them.**
   `ic1` and `ic2` are twice the trapezoidal integrators' states, the same quantities whatever
   `g` is, so a design that changes does not reinterpret what the states hold (Zavalishin's
   topology preservation). With `E = ic1^2 + ic2^2`, a frame of the kernel with `a1` and `a2`
   exact changes it by

   ```
   E' - E = 4 g (v0 v1 - k v1^2)
   ```

   which is an identity in `g` and `k`: with zero input `E` falls or stays, whatever `g > 0` and
   `k > 0` each frame brings, so **no sequence of designs makes a silent filter louder**. The
   model's largest growth over 80,000 frames of a new random design each frame is below zero
   (`ramp`). With an input the identity bounds nothing, and no bound on the states under a moving
   design is claimed: section 8.4 states what is measured.

### 2.3 A cascade

Two or four sections run in series, the first's output the second's input, each with its own row
and states. Sections of one design share `g`, except that a shelf's `g` is its own (section 3.1)
and a shelf is one section only.


## 3. The responses

### 3.1 One section

`A = 10^(gain_db / 40)`. Each response gives the row's `k` and mixes from the spec's `q` and
`gain_db`, and may change `g`:

| Response | `g` | `k` | `m0` | `m1` | `m2` | It is |
|---|---|---|---|---|---|---|
| `lowpass` | | `1/Q` | 0 | 0 | 1 | the cookbook's low-pass |
| `highpass` | | `1/Q` | 1 | `-k` | -1 | the cookbook's high-pass |
| `bandpass` | | `1/Q` | 0 | 1 | 0 | the cookbook's band-pass of skirt gain: its peak is Q |
| `notch` | | `1/Q` | 1 | `-k` | 0 | the cookbook's notch |
| `allpass` | | `1/Q` | 1 | `-2k` | 0 | the cookbook's all-pass |
| `peak` | | `1/Q` | 1 | `-k` | -2 | high-pass less low-pass: unity far from the corner, 2Q at it |
| `bell` | | `1/(Q A)` | 1 | `k (A^2 - 1)` | 0 | the cookbook's peaking EQ |
| `low_shelf` | `g / sqrt(A)` | `1/Q` | 1 | `k (A - 1)` | `A^2 - 1` | the cookbook's low shelf, Q form |
| `high_shelf` | `g sqrt(A)` | `1/Q` | `A^2` | `k (1 - A) A` | `1 - A^2` | the cookbook's high shelf, Q form |
| `morph` | | `1/Q` | | section 3.3 | | a blend of two neighbours |

The eight the cookbook has are the cookbook's coefficients through section 2.1's five, to 4.4e-16
(the first five), 8.9e-16 (the bell) and 1.8e-14 (the shelves) at the model's frequencies, Qs and
gains (`responses`). `peak` and `morph` have no cookbook counterpart and are held to their
transfer functions alone. The names are Simper's, the maintainer's choice (O1); the table's last
column, which the card carries, says which of `biquad_response`'s each is.

The bounds of section 5.2 are on the row, so a bell's are on `1 / (Q A)` and a shelf's on its own
`g`: a bell of +24 dB takes a Q up to 25, and a shelf of 24 dB a corner within a factor of 2 of
the frequency bounds.

### 3.2 Two or four sections

The spec's `q` is not read. Section `i` of `N` takes the Butterworth Q of order `2N`,

```
N = 2:  0.54119610014619698, 1.30656296487637653
N = 4:  0.50979557910415917, 0.60134488693504529, 0.89997622313641570, 2.56291544774150618
```

in that order. The last section's `k` is then `max(k (1 - resonance), 1/100)`, with `resonance`
from 0 to 1. Every section takes the response's mixes with its own `k`.

What that is, response by response, is on the card in these words (`responses`):

- **`lowpass`, `highpass`**: at resonance 0 the Butterworth of order `2N`, -3.0103 dB at its
  cutoff at 1, 2 and 4 sections. Toward 1 the last section's Q rises to 100: a peak of +34.7 dB
  at two sections and +28.8 dB at four.
- **`bandpass`**: the product of `N` band-pass sections of those Qs, not a Butterworth band-pass:
  its peak at resonance 0 is -3.01 dB, at the corner.
- **`notch`, `allpass`**: unity away from the corner at every resonance; the notch deepens and
  the all-pass turns `N` times as far.
- **`peak`**: the sections' peaks multiply: +9.0 dB at two sections and +21.1 dB at four at
  resonance 0, +46.7 dB and +52.9 dB at 1.
- **The floor on `k`** is reached before resonance 1: above 0.98693 at two sections and 0.97437
  at four a larger resonance changes nothing.
- **`morph`** at two or four sections is each section's blend, so between two stops its level
  falls further than one section's (3.3).

**The order** is the sharpest section last (choice J), so its peak meets a signal the earlier
sections have already shaped and its states stay small: a low-pass of four sections at resonance
0 drives no state past 1.6 times a full-scale input at low corners (`fixed`). The cost is noise:
what the earlier sections add passes through the last one's peak. White noise of equal power
entering every section comes out 5.4 dB louder in this order than with the sharpest first at
resonance 0, 11.8 dB at 0.9 and 13.7 dB at 1 (`responses`). In `float` that noise is rounding,
far below the signal; the card states both sides.

`bell`, `low_shelf` and `high_shelf` are one section only: a cascade of them is not a bell or a
shelf of the spec's gain, and `make()` at 2 or 4 sections returns `unsupported` for them (O3).
At one section `resonance` is not read.

### 3.3 The morph

`position` from 0 to 1 walks five *stops*, low-pass, band-pass, high-pass, notch and low-pass
again, each a quarter apart, and between two neighbours the mixes are their linear blend:
`p = 4 position`, `i = min(floor(p), 3)`, `t = p - i`, `m = stop[i] + t (stop[i+1] - stop[i])`.
At 0.125 the mixes are (0, 0.5, 0.5) (`responses`). It is a blend of two outputs of one section,
which the card says in those words; it is not a path through a family of designs with a name,
and its level is not constant along the walk: half way between low-pass and band-pass, and
between band-pass and high-pass, the largest gain is -5.2 dB at one section of Q 0.7071, -8.4 dB
at two sections and -14.4 dB at four (`responses`).


## 4. The public surface

Two public headers, `catenae/svf_design.h` and `catenae/svf.h`, the kernel in
`catenae/detail/svf_kernel.h`, the designer compiled in `src/svf_design.cpp`. Both public headers
are in `catenae/catenae.h`. All of it is in the library's namespace between the two macros.

### 4.1 The response and the spec

```cpp
enum class svf_response : std::uint8_t {
    lowpass, highpass, bandpass, notch, allpass, peak, bell, low_shelf, high_shelf, morph,
};

template <typename S>
struct svf_spec {
    using real = svf_real_t<S>;          // double for double, float for every other format

    svf_response  response;     ///< which of the ten
    real          frequency;    ///< the corner, in cycles per sample
    real          q;            ///< one section: its Q, 1/16 to 100; unread at two or four
    real          resonance;    ///< two or four sections: 0 to 1; unread at one
    real          position;     ///< morph: 0 to 1; unread otherwise
    real          gain_db;      ///< bell and shelves: the gain in dB, -24 to +24; unread otherwise
    std::uint32_t ramp_frames;  ///< frames a stage takes to reach this design from another, at most 2^24

    constexpr svf_spec with_response(svf_response value) const noexcept;   // and one for each member
};
```

The spec is a template because **the designer works in the stage's type**: a `float` stage's spec
holds `float`, so a `float` design is made without one operation in `double`, the conversion of
its arguments included (on a core with no double-precision unit `__aeabi_d2f` is software double,
and the link gate would see it). This is the one place the surface differs from `biquad_spec`,
whose members are `double`. A fixed-point format's spec holds `float` (section 10.6).

The default spec, `svf_spec<S>{}`, is all zeros and is not a design: `make()` refuses a frequency
of 0. A spec is written by name, as every spec is:
`svf_spec<float>{}.with_response(svf_response::lowpass).with_frequency(0.01f).with_q(0.7071f)`.

### 4.2 The design

```cpp
struct svf_numbers {
    float       nominal_latency;        ///< frames; may be below 0 (section 6)
    float       latency_deviation;      ///< frames
    std::size_t tail_frames;            ///< the exact tail
    std::size_t practical_tail_frames;  ///< 120 dB of decay
    float       flush_residue;          ///< the bound after the exact tail
};

template <typename S, std::size_t Sections = 1>
class svf_design {
  public:
    using word_type                       = svf_word_t<S>;                 ///< one of a row's numbers
    using row_type                        = std::array<word_type, 5>;      ///< g, k, m0, m1, m2
    using table_type                      = std::array<row_type, Sections>;
    using derived_type                    = std::array<std::array<word_type, 2>, Sections>;   ///< a1, a2
    static constexpr std::size_t sections = Sections;

    static expected<svf_design, status> make(const svf_spec<S>& spec) noexcept;
    static constexpr svf_design from_table(const table_type& rows, const svf_numbers& numbers,
                                           std::uint32_t ramp_frames = 0) noexcept;

    constexpr const table_type& rows() const noexcept;
    constexpr const derived_type& derived() const noexcept;
    constexpr const svf_numbers& numbers() const noexcept;
    constexpr std::uint32_t ramp_frames() const noexcept;
    constexpr svf_design with_ramp_frames(std::uint32_t value) const noexcept;
    constexpr stage_latency latency() const noexcept;
    constexpr std::size_t tail_frames() const noexcept;
    constexpr std::size_t practical_tail_frames() const noexcept;
    constexpr float flush_residue() const noexcept;
};
```

`svf_word_t<S>` is the sample's own type in floating point and `std::int32_t` in fixed point
(section 10.2). `Sections` is 1, 2 or 4, any other a `static_assert`. The shape is
`biquad_design`'s: the same aliases, and `from_table(d.rows(), d.numbers(), d.ramp_frames())` is
`d` again, bit for bit, which a test holds (CAT-SVF-DESIGN-020).

The design holds `a1` and `a2` beside the rows (O7). A stage that is not ramping then divides
nothing, `reset()` computes nothing, and a ramp's last frame copies the design's `a1` and `a2`
and does not derive them, so a stage that has landed holds the bits of one that never moved,
under any compiler flags (section 8.2). Its size: seven words a section, the numbers and the
ramp, 264 bytes at four sections in `double` (248 where `size_t` is 32 bits), inside the 512 a
configuration may be; the stage asserts its own size, as every stage does.

`from_table()` takes the rows and derives `a1` and `a2` in a constant expression, in floating
point by the one division and one multiplication the designer uses and in fixed point by the
kernel's reciprocal (10.4). It checks what can be checked in a constant expression, exactly:
each word finite, `g` and `k` inside the bounds of 5.2, the words' damping within an eighth of
`2 k a2` (7.1's forms, which are additions and multiplications), the numbers finite and
`ramp_frames` at most 2^24. A failing table does not initialise a constant, and one met at run
time reaches `check::table_rejected`, as `biquad_design`'s does. It does not compute the numbers
and, in fixed point, does not count section 10.5's sums: a table's numbers are its author's, as
`biquad_design`'s are, and a table is written from a design `make()` accepted.

### 4.3 The stage

```cpp
template <typename S, std::size_t Ch, std::size_t Sections = 1>
class svf : public one_to_one {
  public:
    using input_port  = port<S, Ch>;
    using output_port = port<S, Ch>;
    using design_type = svf_design<S, Sections>;

    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false;

    struct state {
        std::array<std::array<svf_word_t<S>, 5>, Sections>               goal;      // the design the state is at or going to
        std::array<std::array<svf_step_t<S>, 5>, Sections>               step;      // a frame's change of each, while ramping
        std::array<std::array<svf_word_t<S>, 2>, Sections>               floor;     // the lower end of g and of k, while ramping
        std::array<std::array<svf_word_t<S>, 2>, Sections>               derived;   // a1 and a2 now
        std::uint32_t                                                    remaining; // frames of ramp left
        std::array<std::array<std::array<svf_state_t<S>, 2>, Sections>, Ch> ic;     // ic1 and ic2
    };

    using workspace = no_workspace;

    constexpr explicit svf(const design_type& design) noexcept;
    static expected<svf, status> make(const svf_spec<S>& spec) noexcept;     // detail/made.h

    constexpr const design_type& design() const noexcept;
    constexpr void set_design(const design_type& design) noexcept;

    void reset(state& st) const noexcept;       // goal = the design's rows, derived = its a1 and a2, the rest 0
    stage_latency latency() const noexcept;     // the design's
    std::size_t tail_frames() const noexcept;
    std::size_t practical_tail_frames() const noexcept;
    float flush_residue() const noexcept;

    std::size_t run(state& st, workspace&, span<const storage_t<S>> in, span<storage_t<S>> out) const noexcept;
};
```

The members `one_to_one` gives are not repeated. The state is a plain aggregate with no
constructor; all-zero storage is "not yet reset", and `reset()` is written (the stage does not
rest at zero: `goal` and `derived` are the design's). The sample type is the first template
argument and always written. The stage is trivially copyable and its size is its design's.

`run()` is `biquad`'s in shape, in place or not. The audit level checks what `biquad` checks:
the indices, and on each call that the thread flushes subnormals to zero when
`CATENAE_FLUSH_TO_ZERO` says it does; in fixed point it also checks that no node left its word
(10.3).

### 4.4 Traits, and the formats before they run

`is_stage` is specialised for `svf<S, Ch, Sections>` as `biquad`'s is. The class is written for
every format in pull request 1, so `tests/q31_traits.cpp` gains
`static_assert(contract<catenae::svf<catenae::q31, 2>>(), ...)` there and not later; until pull
request 2 a fixed-point `make()` returns `status::unsupported` and a fixed-point `run()` is a
`static_assert` whose words a compile-fail case expects.

`status::unsupported` reads "a combination the build or the format does not provide" in
`expected.h`. A bell at two sections is a combination the *stage* does not provide, so that
comment gains "or the stage" in pull request 1, the one change this design makes outside its own
files' contracts, and `docs/contracts/c_abi.md` says the same where pull request 3 gives the
stage its section.


## 5. The designer

### 5.1 The steps

`svf_design<S, Sections>::make(spec)` calls one compiled function, declared in `detail` and
defined in `src/svf_design.cpp` for each real type `R`, `float` and `double`, which fills the
sections' rows and the numbers or returns a status. It is built with contraction off, as the core
is. In `R` throughout, every constant written in `R`:

1. Refuse what section 5.2 lists of the spec.
2. `g = tan(pi f)` for `f <= 1/4`, and `g = 1 / tan(pi (1/2 - f))` above it, so the argument of
   `tan` is never near its pole. Against the `g` of the frequency the `float` holds, over 400
   frequencies from 1e-5 to 1/2 - 1e-4, the plain form in `float` is off by up to 2.2e-4 and the
   two forms by 1.8e-7 (`float`).
3. `A = exp(gain_db ln(10) / 40)` where the response reads the gain; `sqrt(A)` for the shelves.
4. For each section: its Q (the spec's, or 3.2's), `k`, the last section's resonance, the mixes
   by 3.1 or 3.3, then `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`.
5. Refuse what section 5.2 lists of the row and of its words' damping.
6. The numbers: the latency by section 6, the tails and the residue by section 7.
7. In a fixed-point format, round the row to its words and refuse what section 10.5 lists; `a1`
   and `a2` are then made from the rounded `g` and `k` by the kernel's reciprocal as it is made
   once (10.4); the damping of step 5 is computed from the words in integers; and section 10.5's
   sums are counted.

It calls `tan`, `exp`, `sqrt`, `log` and `log1p` in `R` and nothing else of the maths library:
not `fma`, which newlib computes in `double` for a `float`, and section 7.1's exact product is
Dekker's for that reason. A floating-point design is a few thousand operations (step 6's points,
under a hundred a design, each evaluated as it is made and none kept, and at most 64 passes of
7.2's recurrence), scans no grid of a thousand points and searches nothing; its frames are
inside the compiled core's `-Wstack-usage=512`. A fixed-point design also counts, and that is a
loop over the frames of its practical tail (10.5): its cost is the design's, not a constant, and
is stated there. The instruction count and stack of each on the Cortex-M33 are measured by
`bench/icount/design_main.cpp` and the designers' probe and written on the card.
`biquad_design`'s card, for comparison, states 28.2 million instructions for one cookbook
section, nearly all of it its 1,025-point latency scan in software double; what these forms save
against it is measured, and stated under 14.1's As built.

### 5.2 What it refuses

| Status | When |
|---|---|
| `invalid_argument` | a member the response reads is NaN or infinite; `q` not above 0 at one section |
| `out_of_range` | `frequency` below `svf_min_frequency<S>` or above `svf_max_frequency<S>`; a shelf's own `g` outside the `g` of those bounds; `q` outside 1/16 to 100 at one section, and a row's `k` outside 1/100 to 16 (a bell's is `1 / (Q A)`); `resonance` or `position` outside 0 to 1; `gain_db` outside -24 to +24; `ramp_frames` above 2^24; a row that in `S` is not finite; words whose damping `2 (1 - a1 - g a2)` is not above 0 and within an eighth of `2 k a2`; in fixed point, section 10.5 |
| `unsupported` | `bell`, `low_shelf` or `high_shelf` at two or four sections; until pull request 2, a fixed-point format |

A member the response does not read is not looked at, NaN included, as `biquad_spec`'s `gain_db`
is not.

The damping check is the first property of 2.2 made a test: it is computed exactly (7.1), costs
a dozen operations, and inside the bounds refuses nothing in the model (`words`, `tails`). It is
there for the bounds' edges in a type or on a compiler the model did not run, and for
`from_table()`, whose rows no designer made.

### 5.3 The frequencies

`svf_min_frequency<S>` and `svf_max_frequency<S>` are constants of `svf_design.h`, of type
`svf_real_t<S>`, in cycles per sample. Their values are measured before they are written, each by a
test that prints the table its comment quotes, as `min_frequency`'s is:

| S | Lowest | Highest | By |
|---|---|---|---|
| `double` | 1e-5 | 1/2 - 1e-5 | PR 1: the stage against its transfer function at the bounds |
| `float` | 1e-4 | 1/2 - 1e-4 | PR 1: the words' damping, the settled gain and the dead band's table down to 1e-4; the model holds each there (`words`, `float`) |
| q15, q31, Q4.27 | 1e-4 | 0.49 (`g` below 32) | PR 2: a step of 1 LSB and of full scale, and the error against the words' model, at the bounds; the model holds each there (`fixed`) |

A `float` corner at 1e-4 has the dead band of 2.2 with it. The float row is section 13's open
question of `PLAN.md` ("whether `svf`'s form holds it") and its answer, with the dead band's
table, is recorded there when pull request 1 has measured it.


## 6. Latency

A stage reports `{nominal, deviation}` in frames. Both come from the section's group delay as a
function of the prototype frequency `x = tan(pi f) / g`, which is rational in `x`:

```
D(x) = [ k (1 + x^2) / ((1 - x^2)^2 + k^2 x^2)
       - n1 (n0 + n2 x^2) / ((n0 - n2 x^2)^2 + n1^2 x^2) ] (1 + g^2 x^2) / (2 g)
```

the first term the denominator's delay, the second the numerator's (zero where its own
denominator is, the numerator then being a constant or a pure `s` or `s^2`), the factor the
bilinear map's `dx / d omega`. A cascade's delay is the sum over its sections, which share `x`.

**The nominal** is `D` at the response's reference, which the response names and the numerator
does not decide (choice E):

| Reference | Responses | One section's delay there |
|---|---|---|
| DC, `x = 0` | `lowpass`, `notch`, `allpass`, `peak`, `bell`, the shelves; a `morph` past its high-pass stop (`position` above 1/2) | `(k - n1 / n0) / (2 g)` |
| the corner, `x = 1` | `bandpass`; a `morph` up to its high-pass stop | `D(1)`; a band-pass's is `(1 + g^2) / (g k)` |
| Nyquist, `x` infinite | `highpass` | `(k - n1 / n2) g / 2`, which is `k g` for a high-pass |

A morph is referred to the corner over the first half of its walk and to DC over the second
because those are where its level is: referred to DC throughout, as its numerator would have it,
its nominal runs away as `n0` passes through 0 beside the band-pass stop (the audit found
-3,977,526 frames). By this table it is between 15.2 and 22.5 frames at the seven positions the
model prints for a corner at 0.01 and Q 0.7071, 22.523 just before the reference changes and
22.501 just after (`latency`); the card states that there is a step there.

**A nominal can be below 0.** The group delay at DC of a boost is negative: a bell of +12 dB at
0.01 and Q 0.7071 has -33.6 frames, a low shelf of -12 dB and a high shelf of +12 dB -15.9
(`latency`). It is the truth of the filter and is reported; `stage_latency`'s `nominal` is a
`float` and a chain adds it as it is. The card says so, and a test pins the three.

The model: at DC the form is a numeric derivative of the phase to 1.1e-5 across 84 designs; a
high-pass at Nyquist 0.022222 both ways; a band-pass at its corner 127.4078 both ways (`latency`).

**The deviation** is the largest `|D(x) - nominal|` over the points of a set that are in the
band. The set (choice E) is a fixed grid and the points the design itself knows:

- the grid: `x = 0`, `x = 2^(j/8)` for `j` from -32 to 32 (four octaves each side of the corner,
  eight points an octave), and the limit at Nyquist: 67 points;
- for each section, about its corner: `1 +- s min(k, 1) / 2` for `s` of 1/4, 1/2, 1 and 2, and
  where `k^2 < 2` the peak of its gain, `sqrt(1 - k^2 / 2)`, and that value's reciprocal;
- for each section whose numerator has a corner of its own (`n0 n2 > 0`): `x_z = sqrt(n0 / n2)`
  and `x_z (1 +- s min(k_z, 1) / 2)` with `k_z = |n1| / sqrt(n0 n2)`, which is where a notch's, a
  bell's and a shelf's delay turns;
- each edge of the band: between two neighbouring points of the above, one in the band and one
  not, the edge found by 24 bisections of their geometric mean, the point just inside taken.

**The band** is the points whose power gain is at least `(1 - 1/64) / 2` of the largest over the
set, the gain being `((n0 - n2 x^2)^2 + n1^2 x^2) / ((1 - x^2)^2 + k^2 x^2)` a section; for an
all-pass, a bell and a shelf it is every point. The threshold is half power less a sixty-fourth,
-3.08 dB, and is stated so: at half power exactly, a Butterworth's cutoff is a tie that a `float`
design and a `double` design break differently, and their deviations then differ by a fifth (the
audit found 145.61 against 120.70 frames). With the tie inside, a high-pass of four sections at
0.01 is 145.887 both ways (`latency`).

It is a definition over those points, at most 86 of them a design, and not a bound over the
continuum. Against 400,002 points over eight decades under the same band rule, across 1,640
designs (every response, Qs from 1/16 to 100, gains to 24 dB, morphs, cascades at four
resonances), it is at most 1.92 % under (a band-pass) and 1.42 % over (a morph, where the dense
grid is the one that misses an edge) (`latency`). The card states the definition and the battery
pins both margins. The 67 points alone, which the audited design had, report 0.000 frames for a
band-pass of Q 10 whose deviation is 1,665.


## 7. Tails

`tail_frames()` is the *exact* tail: zero frames of input after which, from any state the type
can hold, the output is within `flush_residue()` (the stage contract's words; short, as
`biquad`'s definition is, of a state so near the type's largest that its first frame overflows).
`practical_tail_frames()` is 120 dB of decay. `biquad_design` finds its tails by multiplying a
cascade's transition in; this designer bounds them from the words the stage holds, and the oracle
its battery holds them against is this stage's own kernel, run in `S` (choice A): `biquad`'s
search is of another filter's states.

### 7.1 One section's transition, from its words

A stage holds `g`, `a1` and `a2` as its type rounds them, and those three, not the row, are the
filter (choice D). In the stage's own states a frame of zero input is `ic' = C ic`, a frame of
input `v0` adds `b v0`, and the section's output is `c . ic + d v0`:

```
C = [ 2 a1 - 1       -2 a2     ]     b = (2 a2, 2 g a2)
    [ 2 g a1      1 - 2 g a2   ]     c = (m1 a1 + m2 g a1,  -m1 a2 + m2 (1 - g a2))
                                     d = m0 + m1 a2 + m2 g a2
```

With `q = g a2` and `h = 1 - a1 - q`, the trace of `C` is `2 (a1 - q)` and its determinant
`1 - 2 h`, both exactly, so `2 h` is the section's *damping*: what a frame takes from the
determinant. For the row it is `2 k a2`. The poles are `a1 - q +- sqrt(h^2 - 4 a1 q)`.

**The damping, exactly.** `h` is a difference of nearly equal numbers and is computed with no
rounding that matters: `p = 1 - a1` and the part that subtraction rounded away,
`e_p = (1 - p) - a1`, which is exact because `a1 <= 1`; `q` and the part its product rounded away,
`e_q`, by Dekker's split (the factor 4097 in `float`, 134217729 in `double`), which is exact
without a fused multiply; then `h = (p - q) + (e_p - e_q)`. In `float` this is the exact damping
of the words to 9.7e-8 relative over the designs of 5.2's bounds (`words`). It is what `make()`
and `from_table()` compare with `2 k a2`, and what the tails are made from.

**The decay**, in nepers a frame, of the slower pole:

```
h <= 0:                 none: the design is refused (5.2)
h^2 < 4 a1 q:           complex poles of radius sqrt(1 - 2 h):  decay = -log1p(-2 h) / 2
otherwise, r = sqrt(h^2 - 4 a1 q):
                        margin = 2 min( q (1 + 2 a1 / (h + r)),  a1 (1 + 2 q / (h + r)) )
                        decay  = -log1p(-margin)
```

The two margins are 1 less the upper pole and 1 plus the lower, each written as a sum of positive
terms. Nothing here subtracts nearly equal numbers and nothing passes through a pole radius: a
radius within `1e-6` of 1, formed and then given to a logarithm, loses the digits the decay is
made of, which is how the audited design's float tails came out half as long as the filter's.
The argument of `log1p` is capped at `1 - 2^-20`, so the deadbeat row (`g = 1`, `k = 2`, both
poles at 0, which is what `float` makes of 0.25 of the rate and Q 0.5) has a decay of 13.9 nepers
a frame and not an infinite one.

`rho = exp(-decay)`. `C` is a contraction in the 2-norm for the row; its eigenvectors' condition
is `kappa = sqrt((2 + k) / |2 - k|)`, taken as 1e6 where `|2 - k|` is below 1e-6; and for every
`m`, `||C^m|| <= min(kappa, (1 + sqrt(2) m) / rho) rho^m`, the second bound serving where the
poles are close to coincident and `kappa` is large.

### 7.2 The bound

Over the sections in order, with `need = nepers + ln(2) / 2` (`nepers` the logarithm of the ratio
the tail spans) and `slowest` the least of the sections' decays, iterate from `n = need / slowest`:

```
growth(n):  drive = 0, radius = 0, worst = 0
            for each section (rho, kappa, |b|, |c|, |d|):
                kap   = min(kappa, (1 + sqrt(2) n) / rho)
                top   = max(rho, radius)
                gap   = |rho - radius|
                conv  = (gap n <= top ? n : top / gap) / top
                mine  = kap (1 + |b| drive conv)
                drive = |c| mine + |d| drive;  radius = top;  worst = max(worst, mine)
            return ln(worst)

n <- (need + growth(n)) / slowest        until it moves by less than half a frame, at most 64 times
tail = ceil(n (1 + 2^-10)) + 2 Sections, and the largest size_t where that does not fit
```

`mine` bounds a section's state, in units of `top^n`, from its own start and from what the
sections before it feed it; `drive` is what it feeds the next. `|b| = 2 a2 sqrt(1 + g^2)`. `conv`
is written with no test of two floats for equality. The two frames a section are the deadbeat
design's, whose states are zero after two frames. The tail saturates, as `decay_frames` does: a
`double` cascade of four sections at 1e-5 of the rate and resonance 1 has 4,545,029,804 frames,
past a 32-bit `size_t` (`tails`).

**Against the words' own transition.** The model multiplies the transition of the stored words
in, in `double`, and walks three periods of the lowest corner past the crossing so that a
ringing norm is not caught on a dip. Over 1,112 designs in `float` and the same 1,112 in
`double` (1, 2 and 4 sections; eight frequencies from 1e-4 to 0.4999; every response, the bell,
the shelves and the morph among them; Qs from 1/16 to 100 at one section, gains to 24 dB,
resonances of 0, 0.5, 0.95 and 1), with the bound evaluated in the design's own type, the bound
is shorter in none, over the type's whole range and over 120 dB. It is longer by at most 1.055
times over float's range and 1.593 times at 120 dB (four sections, notch, resonance 1, at 1e-3:
750,621 frames against 471,197); in `double` by at most 2.714 times, at the design one rounding
from deadbeat, 209 frames against 77, where the cap on the decay sets it (`tails`). A float
low-pass of one section at 0.01: 3,997 frames against 3,985 over the whole range, 341 against
332 for 120 dB.

**Against the kernel itself.** The transition is exact arithmetic on the words; the stage rounds
every operation. The `float` kernel, run from 192 starts of norm 1 at the eight corners nearest
the frequency bounds and Qs up to 100, falls 12 nepers in at most 0.9725 of the bound's frames
(`tails`): rounding does not slow the decay past the bound where the model looked. That is
measured and not proven, and the battery's `Tails` test is this run again in C++, in `float` and
in `double`, over the whole of each range for the designs short enough to run.

### 7.3 The level, the exact tail and the residue

The states of a `float` filter do not decay to zero and do not reach the smallest normal value.
Under flush-to-zero a result below the smallest normal value becomes 0, and once `a2 v3` or
`g v1` flushes the integrators stop being fed: the states stay where they are, for good. The
level they stop at is the design's, not the type's (choice D), and the design states a bound on
it that is proven, not fitted.

**The bound.** A flushed result is wrong by less than one smallest normal value, `t`. A frame of
the kernel has three results that can flush on the way to `v1`, two more on the way to `v2` and
one in each state's update, so a frame under flush-to-zero is the exact frame with something
added to each state: at most `7 t` to `ic1` and `(6 g + 5) t` to `ic2`. The kernel is linear, so
what the states can be held at is what those additions sum to through the filter:

```
total  = min( kappa / (1 - rho),  1 / (rho (1 - rho)) + sqrt(2) / (1 - rho)^2 )     # the sum of ||C^m||
level  = total sqrt(7^2 + (6 g + 5)^2)                                              # in units of t
state  = 2 level + total |b| feed                                                   # this section's states
v1     = (a1 + a2) state + a2 feed + 3;    v2 = state + g v1 + 2
feed   = |m0| feed + |m1| v1 + |m2| v2 + 5                                          # its output, the next one's input
```

from `feed = 0` at the first section. `1 - rho` is not formed by a subtraction: it is the margin
itself where the poles are real and `2 h / (1 + sqrt(1 - 2 h))` where they are complex. The
`total` is 7.1's bound on a power's norm, summed; the model's sum of the true norms is at most
0.998 of it over 38 designs (`stall`).

**The exact tail** is 7.2's bound for `nepers = ln(largest finite / (level t))`, `level` the
least of the sections': the frames in which the states' own decay brings them from anything the
type holds down to the level. By then each section's states are within `state` (their decay has
reached `level`, and what flushing adds is at most `level` more, with what the sections before
feed it), and the output is within the last `feed`. For a float low-pass at 0.01 that is 169.88
nepers and 3,857 frames, where the type's whole range would be 176.06 and 3,997 (`stall`).

**The residue** is the last `feed` times `t`, as a `float`: for a float low-pass of Q 0.7071,
9.4e4 smallest normal values at 1e-4 of the rate, 1.0e3 at 0.01, 4.2e8 at 0.4999. A `double`
stage's is below anything a `float` holds and is stated as float's smallest positive value, as
the stage contract has it. It is a bound and is loose where the filter is sharp or stacked: over
the 1,112 float designs of 7.2 the largest is 1.7e-13 (a cascade of four at 0.4999 of the rate),
-256 dB re 1.

**Measured**, with every result flushed below the smallest normal value and again with none
flushed: 546 float designs (nine corners from 1e-4 to 0.4999, Qs from 1/16 to 100, every
response, bells and shelves of 24 dB), each from a state 5,000 times its level. After the tail's
frames the states are at most 0.175 of `state` and the output 0.172 of the residue, in both
modes; the last frame above `state` is at most 0.82 of the tail; and where the states finally
stop they are at most 0.106 of `state` flushed and 0.034 not. Four cascades of four sections,
flushed: at most 0.015 of `state` and 0.0002 of the residue (`stall`). The battery's test is
this, on the stage, with the thread's flush-to-zero on and off.

The audit's own estimate of the level, the smallest normal value times `1 / a1 + 1 / a2`, is not
a bound: a low-pass of Q 1/16 at 0.01 stops at 10.3 times it, and one of Q 10 at 0.4999 is still
above it at 1.46 times the frames its decay to that level takes (`stall`).

**With flush-to-zero off** the states go on down through the subnormals to that mode's own
level, and the frames between are subnormal arithmetic, which on some cores is slow. The card
says so beside `CATENAE_FLUSH_TO_ZERO`.

**While it ramps** the stage reports its design's tail, which is the design it is going to, and
reports it from the moment `set_design()` returns, before any frame has moved. A stage flushed
mid-ramp needs more than that, and by 2.2's identity not much more: with zero input nothing
grows while the ramp runs, so after the frames of ramp left the stage is at its design with
states no larger than they were, and its tail then holds. The frames of ramp left are at most
the design's `ramp_frames`, so `ramp_frames + tail_frames()` of zero input is enough from any
point of a ramp. The card states that as a limit and a test pins it.


## 8. The ramp

### 8.1 The law

A call of `run()` with no frames does nothing. Otherwise it begins by comparing the state's
`goal` with the design's rows, bit for bit. Where they differ a ramp starts: with
`R = ramp_frames` of the *new* design,

- `R == 0`, or (floating point) a word of the state's row is not finite: the state's `goal` and
  `derived` become the design's and `remaining` 0. A jump.
- otherwise, for each of a section's five words, `now` is the word as the last frame applied it,
  by the same inline function of the old `goal`, `step`, `floor` and `remaining` that applied it;
  then `step = (new - now) / R`, `goal = new`, `remaining = R`, and for `g` and `k`
  `floor = min(now, new)`.

Then each frame while `remaining > 0`: `remaining -= 1`; where `remaining` is still above 0 each
word is `goal - step * remaining`, `g` and `k` not let below their `floor`, with
`a1 = 1 / (1 + g (g + k))` and `a2 = g a1` from the words just made; at 0 the words are the
goal's own and `a1` and `a2` the design's, copied and not computed (a goal of -0.0 is applied as
-0.0). The frame is filtered with those.

The compare is of the rows. A design that differs from the one being ramped to only in its
`ramp_frames` starts nothing and changes nothing of the ramp in progress: its `ramp_frames` is
read when a ramp next starts.

This is `gain`'s ramp over five words a section. A word is computed from the goal and the frames
left and never accumulated, so the ramp's `R`-th frame applies the new design exactly, and the
state at any frame does not depend on how the frames were split among calls. Because a ramp
starts only in a call that has a frame to filter, `now` is always a word some frame applied; a
design set and replaced before any frame ran is never ramped from.

The `floor` is what keeps a ramped `g` and `k` inside the two ends, and so inside the bounds of
5.2 that both ends met: `step * remaining` is rounded, and for a ramp of more than 2^23 frames
its rounding could carry a rising word a last bit below where it started. The model finds no
word below its start in the first 4,096 frames of a ramp across the whole frequency range over
2^16 and 2^24 frames (`ramp`); the floor is two comparisons a section a frame for the case the
model did not find. `ramp_frames` is at most 2^24
so that `remaining` is exact in a `float`.

### 8.2 Exactly the new design

After the last ramp frame the state's `goal` is the design's rows and its `derived` the design's
`a1` and `a2`, the designer's own bits. Nothing in the stage's header computes a value that a
steady stage then uses, so a consumer's contraction flags cannot make a landed stage differ from
a fresh one. What the ramp frames themselves compute is under the consumer's flags, as every
header template's arithmetic is; the battery pins them with contraction off.

### 8.3 What a ramp is, on the card

- It is a smoother, not a sweep. A sweep is a series of designs its caller posts, each exact;
  between two of them the ramp is linear in `g`, in `k` and in the mixes.
- Linear in `g` is linear in frequency well below the rate (`g` is `pi f` within 1 % up to 0.055
  of the rate). Toward half the rate the frequency runs ahead of a straight line: half way in `g`
  from 0.01 to 0.45 of the rate is 0.40, nine tenths of the way.
- Linear in `k` is not linear in Q: half way from Q 1 to Q 10 is Q 1.8.
- A bell part way between two bells of one corner is a bell (its row is `m0 = 1`, `m2 = 0`, and
  any such row is one), though not the bell at a gain or a Q half way. A shelf part way between
  two shelves is not a shelf: a shelf's row ties its `g` and both mixes to one `A`, and a blend
  does not keep the tie. It is a filter within the bounds, with a response between the two.
- A change of response is a blend of mixes over the same ramp.
- `ramp_frames` is the new design's: each design says how it is arrived at.

### 8.4 What moving the design does to the states

**Proven:** with no input, nothing. `ic1^2 + ic2^2` does not grow, whatever the designs and
however fast they change (2.2's fourth property), to the rounding of `a1` and `a2`.

**Not proven:** any bound with an input. The steady filter's own worst case is the measure to
hold a moving one against: for an input within 1, a state can reach the sum of the magnitudes of
its impulse response, which for a sharp section is about `4 Q / pi` (127.5 at Q 100, where
`4 Q / pi` is 127.3, `fixed`).

**Measured** (`ramp`), among four extremes (low-passes of Q 20 at 0.0005 and at 0.49 of the rate,
a band-pass of Q 50 at 0.2, a low-pass of Q 0.5 at 0.02), each change a jump: with noise within
1 as input and a new design every 7 frames, the largest state is 16.9; with the input's sign and
the design both chosen every frame to raise the states most, 643.8; and the largest that any of
the four reaches alone on its own worst input is 810.9. So the hardest sequence the model can
make does not pass the hardest steady design, and nothing shows that none can.

The card states those three figures as a limit, with the test that prints them, and that in
fixed point the states saturate where a sequence does drive them (10.3). The audited design's
figure here measured a sequence of jumps on noise and called it a sweep's bound; it was neither.

### 8.5 Its cost

A steady frame is 2.1's kernel. A ramp frame adds, once a section and not a channel, five
multiply-subtracts, two comparisons, one division and one multiplication in floating point;
fixed point's is section 10.4. The compare at the head of `run()` is five words a section a call.


## 9. Floating point

`float` accumulates in `float` and `double` in `double`; there is no wider intermediate. The
kernel is one inline function of `detail/svf_kernel.h`,

```cpp
template <typename T>
constexpr T svf_frame(const std::array<T, 5>& row, const std::array<T, 2>& derived, std::array<T, 2>& ic, T v0) noexcept;
```

written exactly as section 2.1 writes it, each line one statement, so that the order of
operations is the document's. `run()` has two loops:

- **steady** (`remaining == 0`): for each channel, the sections' rows in locals, the frames in
  order, each frame through the sections. Channel-outer, so a channel's states stay in registers.
- **ramping**: for each frame, the rows and derived values for the frame (section 8.1), then each
  channel through the sections; when `remaining` reaches 0 the rest of the call is the steady
  loop.

The two give the same bits for the same frame: a ramp frame and a steady frame call the one
kernel with the row in the same words.

What `float` does not hold is stated on the card with the test that prints it: the dead band
(2.2), the level its states stop at (7.3), and a corner right to the last bits of `g`, 1.8e-7 of
it (5.1).

Subnormals are the host's flush-to-zero (`CATENAE_FLUSH_TO_ZERO`), checked at audit on each
call as `biquad` checks it; the stage flushes nothing a frame. A non-finite input stays in the
states until `reset()`; the card says so and says `sanitize` before the filter is the remedy, and
the battery pins the first.

The audio path calls no function of the maths library, and `svf.h` does not include `<cmath>`.
Two images hold that to the linker (choice B): pull request 1's, which links
`svf_design<float, 4>::make()` and a `float` stage with a ramp and nothing else, gated to no
software double; and pull request 3's probe of the stage alone, from a table.


## 10. Fixed point

Fixed point is new design, and `PLAN.md` asks that each choice be measured before it is made.
The audit found the first candidate's q15 column unable to keep its promises (states 9 bits below
the sample: steps that settled a bit off, shelves resting at -8 to 7, limit cycles at Q 64), its
headroom rule not a bound, a +24 dB shelf outside its words, its ramp a jump at low frequencies
and a wrapped state able to ring for good. This section is the design after choices F to I, and
the model's integer kernel (`class Fixed`) is this section's, bit for bit, in all three formats.
What it cannot show is cost, which pull request 2 measures before it fixes anything (10.8, and
what it measured, 10.9); q15 on 32-bit states, measured for P1, is 10.10, and what is built of
it 10.11.

### 10.1 Why not the biquad's ladder

`detail/iir_fixed.h` keeps a direct form's joints at the sample's precision with guard bits and
truncates once a section. This form multiplies its own states by `g`, which at 1e-4 of the rate
is 3.1e-4: an integrator whose step `g v1` is below half the state's last bit does not move, and
a filter whose states are as coarse as its samples stalls short of its input. So the states are
wider than the sample by more than `g`'s smallest value takes away, in every format.

### 10.2 The words

One kernel, in `int64_t` states, for all three formats (choice F):

| | q15 | q31 | Q4.27 |
|---|---|---|---|
| state (`ic1`, `ic2`, and the nodes) | Q8.55 in `int64_t` | Q8.55 in `int64_t` | Q12.51 in `int64_t` |
| below the sample's last bit, `u` | 40 bits | 24 bits | 24 bits |
| above the format's range | 8 bits: 256 of its full scales | the same | the same |
| `g`, `k`, `m0`, `m1`, `m2` | Q5.26 in `int32_t` | the same | the same |
| `a1`, `a2` | Q1.30 in `int32_t` | the same | the same |
| products | 32 by 64 bits, summed in a wide accumulator | the same | the same |

`g` below 32 is a corner up to 0.4901 of the rate (`tan(0.49 pi)` is 31.8), and a high shelf's own
`g`, which is `g sqrt(A)`, up to 0.4802 at +24 dB. The mixes below 32 (choice H) admit that
shelf, whose middle mix is -16.78 at Q 0.7071 and which the audited Q4.27 words did not hold: a
high shelf of +24 dB fits from Q 0.371 up and a bell from Q 0.117 (`fixed`). `a1` is in (0, 1),
and `a2 = g a1` is at most `1 / (2 + k)`, below 1/2, so both fit Q1.30. "Full scale" below is the
format's own range: 1 in q15 and q31, 16 in Q4.27.

Q5.26 is what `g` costs at low corners: at 1e-4 of the rate its word is 21,083, so the corner is
right to 2.4e-5 of itself, where `float`'s is right to 1.8e-7. Against the ideal design that is
the larger error (10.3).

### 10.3 The kernel

With `rnd(v, n)` a right shift by `n` rounded half up, `sat(v, L)` a clamp to `+-L` full scales,
`S = 180` and `X = 64`:

```
v0  = sample << u                        # the first section; a later one takes the joint
v3  = v0 - ic2
v1  = rnd(a1 ic1 + a2 v3, 30)
v2  = clamp to the word (ic2 + rnd(g v1, 26))
ic1 = sat(2 v1 - ic1, S)
ic2 = sat(2 v2 - ic2, S)
acc = m0 v0 + m1 v1 + m2 v2              # exact, 26 fraction bits below the state's
joint = sat(rnd(acc, 26), X)             # between two sections
out   = saturate to the sample (rnd(acc, 26 + u))     # the last section
```

Two roundings a section a frame and one more at its output, each of a full-width sum, half up.
Every shift of a signed value is `shift_right` (DEV-007). The sums are exact in limbs, with no
128-bit type. `detail/iir_fixed.h`'s `wide_accumulator` was to be extended for them; pull request
2 found its limbs the wrong shape, since every product here is an int32 word times an int64
state, and wrote the kernel's own, `svf_sum` in `detail/svf_kernel.h`: a sum `high 2^32 + low`
of two int64, each product formed from two of int32 x int32 (the state's high word, read from
the unsigned word so that a 32-bit target keeps each product 32 x 32, and its low word read as
signed, with the one correction that makes exact), `low` carried into `high` after two products,
rounded half up at any shift from 1 to 66. `wide_accumulator` and the biquad's kernel are
unchanged. The kernel's outputs, states, `a1` and `a2` are the model's bit for bit over 180 runs
of every format, noise and square drives, saturated and random states among them.

**The output's sum is exact only if it fits.** With the input within 64 full scales, `v1` within
242 and `v2` within 256, `m0 v0 + m1 v1 + m2 v2` is below 2^95 only where `64 |m0| + 242 |m1| +
256 |m2|` is below 2^14 full scales; mixes each just under 32, which 10.5's bounds allow, pass it.
So `make()` and `from_table()` also refuse, with `out_of_range` and `check::table_rejected`, mixes
whose weighted sum is 2^40 or more in the words, and a mix of -32, whose magnitude no word holds.
No response within its bounds reaches it: the heaviest, a high shelf of +24 dB whose `m1` is near
32, weighs under 12,600 full scales. The refusal is for a table's words.

**The two states saturate** (choice G), at 180 full scales, and the joint at 64. Those two
limits are what keep every node in its word with no further check:

- `|v3| <= X + S = 244`;
- `|v1| <= a1 S + a2 (S + X) = (S + g (S + X)) / (1 + g (g + k))`, at most 241.6, at `g = 0.505`,
  whatever `k`;
- `v2` can pass the word, and is clamped to it: where it does, `2 v2 - ic2` is past `S` either
  way (`2 * 256 - 180 > 180`), so the state that results is the same;

all below the word's 256. The audit level checks it a frame.

**A saturated filter comes back.** A state that wraps can lock a section into a full-scale
oscillation that never ends, which the audit showed of the first candidate. A state that
saturates cannot: with zero input the exact kernel never raises `ic1^2 + ic2^2` (2.2's fourth
property), and a clamp never raises the magnitude of what it clamps, so the sum does not grow
through saturation either, and falls as it does without. In the model, each format's kernel
driven into its limit by full-scale noise and by a full-scale square wave at the corner (Q to
100, corners to 0.49), then given zero input, returns to an output of 0 in 8 runs of 8; from 60
random states anywhere within the limit it decays in 60; and no node leaves the word in any run
(`fixed`).

**Its error.** Against a double model of the design's own rounded words, with tones through
seven designs from the lowest corner to 0.4 of the rate, resonant ones among them: q15's error is
-100.1 to -101.2 dBFS rms, where rounding to 16 bits alone is -101; q31's is -197.4 to -209.2,
where rounding to 32 bits is -197.4; Q4.27's is -172.5 to -173.5, where rounding to its last bit
is -173.3 (`fixed`). So the kernel's own
roundings are below the output's in every case run. Against the *ideal* design the error is the
words': -88 dBFS at worst in each format in the model, at 1e-4 of the rate and Q 50, where `g`'s
2.4e-5 moves a sharp peak. The battery's figure, which the card states, is lower, since it runs a
tone at 0.98713 of the corner, inside the peak, and Q 100 beside Q 50: -76.6 dB of 1 in each format
at Q 100 and -77.8 at Q 50, for a tone whose ideal output is half of 1; the stage against its own
words' model is within 0.1 dB of its output's rounding in every case there (CAT-SVF-022, 023,
`build/tests/catenae_tests_svf --gtest_filter='*ModelOfItsWords*:*IdealDesign*'`).

**A step settles on its input, exactly.** Low-passes at 1e-4 and 1e-3 of the rate, Q 0.5, 0.7071
and 1 and four sections, steps of full scale either way, of 1 LSB either way, of 327 and -7345
(the two the audit found a bit off) and random levels, each held for the frames its tail takes:
44 of 44 settle on the input's own value in each format (`fixed`).

### 10.4 The reciprocal

`a1 = 1 / (1 + g (g + k))` is needed where the design is made and on each frame of a ramp.

**Made once** (the designer, `from_table`): `d = 2^52 + g (g + k)`, exact in 52 fraction bits since
both words are Q5.26, and below 2^63; a 32-bit quotient `r = 2^50 / (d >> 32)`; one Newton step in
exact products, `r <- (r (2^83 - d r)) >> 82`, which are up to 115 bits and are formed in the same
limbs, in a constant expression where `from_table()` asks. Over 100,000 random words from 1e-4 of
the rate to `g` of 32 and `k` from 1/100 to 16 it is within 1.0007 LSB of Q1.30 below the exact
quotient and never above it, and the words' damping is within an eighth of `2 k a2` in every one
(`fixed`). `a2 = rnd(g a1, 26)`.

**Followed through a ramp** without a divide a frame, as D58 asks: where this frame's `d` is
within `d >> 8` of the frame before's, two Newton steps from the frame before's `a1`; otherwise
the first way. The test is made every frame, on the two `d`s, and costs a subtraction and a
comparison. Through 300 random ramps of 1 to 16,384 frames between random ends, 452,492 frames
in all, the result is within 1.20 LSB on every frame; 439,969 frames took the two steps and
12,523 the quotient (`fixed`). What each way costs on each core is 10.9's: the two steps are the
cheaper by 22 to 30 instructions a section on the Cortex-M cores and by 116 on Hexagon, which
has no divide instruction.

### 10.5 What `make()` accepts

For an input within full scale, the largest a state can reach is the sum of the magnitudes of the
impulse response from the stage's input to that state: the input that reaches it is the sign of
that response reversed. The audited design's rule (a sine's gain times a constant) was not a
bound, and its evidence, a square wave at the corner, was not the worst input. A closed form for
the sum that is tight for a cascade was looked for and not found: the product of each section's
own bound over-states a resonant cascade of four by two orders. So `make()` counts it (choice H):

- it runs the cascade's impulse response in the designer's `float`, from the words, over the
  frames of the design's practical tail, summing the magnitudes of each section's two states and
  of each joint, a block of 4,096 frames at a time into the totals; a state that falls below
  2^-100 is set to 0, which no sum can feel, so that a thread that does not flush to zero computes
  no subnormal through the long tails, which pull request 2 found many times slower on the host;
- it refuses, with `out_of_range`, a design in which a state's sum times `1 + 2^-10` passes 180
  or a joint's passes 64.

The frames past the practical tail hold at most 6.8e-7 of the sum over six designs, sharp and
stacked ones among them (`fixed`), which the `2^-10` covers a thousand times. An accepted design
therefore never saturates on an input within full scale, while it is steady.

**The cost** is the design's, not a constant: 9,049 frames for a low-pass at 0.01 and Q 20, and
4.5 million at 1e-4 and Q 100 (`fixed`), each frame about 80 instructions a section on a core
with a floating-point unit, 35 on Hexagon and 964 in software float (10.9). So the first is
731,262 instructions on the M4F and 9.0 million on the soft-float M4, and the second 354 million
and 4.35 billion: at the lowest corners, and in software float, it is not something to do
between two blocks. The card states the count as a formula (the practical tail's frames times
the sections), and a design that must be made cheaply there is made ahead and kept as a table,
which `from_table()` takes without counting (4.2). This is the one place a design of this stage
is not a few thousand operations, and D58's sentence on the designer's cost says so.

**The accepted set**, on the card as these tables (`fixed`). One section, any response but a
bell or a shelf (the states do not depend on the mixes): the largest Q of 1, 2, 4, 6, 8, 10, 15,
20, 25, 30, 40, 50, 60, 70, 80, 90 and 100 that is accepted:

| Corner | 0.01 | 0.1 | 0.2 | 0.25 | 0.3 | 0.35 | 0.4 | 0.45 | 0.48 | 0.49 |
|---|---|---|---|---|---|---|---|---|---|---|
| Q | 100 | 100 | 100 | 80 | 80 | 60 | 40 | 20 | 8 | 4 |

A state's sum is about `4 Q / pi` at low corners (127.5 at Q 100) and grows with `g` above a
quarter of the rate, where `ic2` carries `g` times the band-pass node. A bell's and a shelf's
states are those of their own `g` and `k`: a bell of +24 dB is accepted to its bound, Q 25, up to
0.1 of the rate and to Q 20 at 0.25; a low shelf of +24 dB to Q 100 at 0.01, 0.1 and 0.25; a high
shelf of +24 dB to Q 100 at 0.01 and 0.1 and Q 60 at 0.25.

Two and four sections: the largest resonance of 0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95,
0.96, 0.97, 0.98 and 1 that is accepted, at corners of 0.01, 0.1, 0.25 and 0.4:

| Response | Two sections | Four sections |
|---|---|---|
| `lowpass`, `highpass`, `bandpass` | 1, 1, 1, 0.98 | 1, 1, 1, 1 |
| `notch` | 1, 1, 1, 1 | 1, 1, 1, 1 |
| `allpass` | 1, 1, 0.98, 0.96 | 1, 1, 0.97, 0.92 |
| `peak` | 1, 1, 0.98, 0.96 | 0.95, 0.95, 0.92, 0.85 |

At resonance 0 nothing is near a limit: the largest state of any of them is 26.2 full scales (a
`peak` of four sections at 0.4) and the largest joint 5.7.

The stage's own `make()`, which counts in `float` where the model counted in double, gives every
entry of these tables, and at 0.4 of the rate accepts a bell of +24 dB to Q 10, a low shelf to 70
and a high shelf to 20 (`svf_fixed.TheAcceptedSetIsItsTables`). Each one-section design at the
set's edge, driven in the stage by its own worst input, keeps its states within the limit: at
most 176.2 full scales, 0.979 of it, a low-pass at 0.3 and Q 80, and 127.4 at 0.01 and Q 100
(`svf_fixed.NoAcceptedDesignSaturatesOnItsWorstInput`).

**What acceptance does not cover.** A design is accepted at rest. While it ramps, and after a
jump, no bound on the states is proven (8.4), and an input past full scale, which Q4.27 can
carry, is past the premise. In each case the states saturate and the filter comes back (10.3):
that is the behaviour, and the card says so.

`make()` also refuses, with `out_of_range`, a `g` of 32 or more, a `k` or a mix of magnitude 32
or more, and a `g` or `k` that rounds to 0. `from_table()` checks the words' ranges and their
damping (4.2), by `check::table_rejected` or by not compiling.

### 10.6 The designer

A fixed-point design is made in `float` (O4): the row in `float` by section 5, rounded to the
words. The mixes that are exact in the formulas (0, 1, -1, -2) are exact in the words. `-k` in a
high-pass's or a notch's mix is the negation of the `k` word itself, not a second rounding, so
the numerator's zero is where the denominator's `k` puts it. A high shelf's `m2` word is `2^26`
less its `m0` word, so `m0 + m2` is 1 in the words and its gain at DC is 1 exactly; a low
shelf's `m0` is 1 exactly and so is its gain at half the rate.

The words' damping is computed from the three integers, exactly (the model's is a 64-bit
expression in 56 fraction bits), and the forms of section 7 then run in `float` from it.

**The tail and the residue** are section 7.3's with the roundings in the flushes' place. A frame has
two roundings, each at most half the state's last bit, so the frame is the exact one with at most 1
of those bits added to `ic1` and `g + 1` to `ic2`, and the same sums give a bound on where the
states rest and on what the output can then be. The exact tail is 7.2's for the nepers from the
limit, 180 full scales, down to that level. `flush_residue()` is 0 where the output's bound is under
half the sample's last bit, and the bound, in the format's own units, where it is not: a q15's or
a q31's full scale, and Q4.27's 1, which is a sixteenth of its range. Over 114 designs (four
responses at five corners from 1e-4 to 0.4 and Qs from 0.5 to 100, cascades of four, low shelves of
+24 dB) it was 0 for all 114 in q15 on the 64-bit kernel, 40 bits below the sample, and for 107 in q31
and in Q4.27, the largest of the other seven being 7.9 of the sample's last bit (`fixed`). Measured,
the output from zero input is 0 in every run of every format, shelves of +24 dB and Q to 64 among
them, 32 runs each, and the states at rest are at most 0.102 of their bound. So a residue above 0
here is a bound that could not be brought under half a bit, not a limit cycle that was seen; the
audit's limit cycles at Q 64 were the 9 bits. 10.11 replaces this bound and the exact tail in
every fixed format, by one of the output from each rounding, under which all 114 are 0 in q31 and
Q4.27.

The alternative, an integer designer with a table for `tan`, would buy the last bits of `g`'s
precision at the cost of the table; the maintainer chose `float`.

### 10.7 The ramp's words

`step` is `std::int64_t` and holds 30 fraction bits (choice I):
`step = ((new - now) << 30) / R`, toward zero, and a word is
`goal - ((step * remaining) >> 30)`. The product is below 2^62 in magnitude, the word is between
the two ends without a clamp, and the last frame's is the goal. The audited step was the integer
quotient alone, which for `g` at low corners is 0: the whole of a ramp from 20 to 30 Hz at 48 kHz
happened on its last frame. With the fraction, that ramp's words run from 87,845 to 131,768 over
48,000 frames, the first frame's being 87,846 and the one half way 109,807 (`fixed`).

### 10.8 What pull request 2 measures before it fixes anything

The model has run this section's arithmetic. It cannot run its cost.

1. The 64-bit kernel on the soft-float Cortex-M4, steady and ramping, at 1, 2 and 4 sections, in
   q15, q31 and Q4.27, beside `biquad`'s counts. This is choice F's condition: if q15's cost
   there is refused, q15 keeps 32-bit states, with a lowest frequency for each response and its
   promises stated as bounds, and that column is designed then.
2. The count of 10.5 in `make()`, on the same core and on one with a floating-point unit, for
   the three designs the card names.
3. The reciprocal's two ways, on the M4 and on Hexagon, and whether the two Newton steps are
   worth their code against the quotient on each.
4. The steps, the zero-input runs and the saturation runs of 10.3 and 10.6 again, in C++, over
   grids wider than the model's, and the lowest frequency each format holds by them.
5. The accepted set's tables from the stage's own `make()`, and for each accepted design of the
   grid the stage itself driven by its worst input, its states read against the limit.

Each result is a test that prints its table and a line on the card. Where one differs from the
model, the model is corrected first and this section with it.

### 10.9 What pull request 2 measured

The counts are Bench run 47651622555's, at `9b0e08a`, copied from its `measured-<key>.json`
artifacts: the ratchet's own scenarios (`bench/icount/svf_main.cpp` and `design_main.cpp`),
counted on each key as `bench/README.md` says, `scripts/icount.py --key KEY --build-dir BUILD
--plugin PLUGIN --report-only` with `--prefix catenae_icount_svf_` or `--prefix
catenae_icount_callmax_design_svf`; the soft-float M4's were counted here first and are the run's
to the instruction. They are baselined from Bench run 47727083376 at `c8da4c9` (`bench/README.md`),
whose stage counts are these to the instruction and whose design counts are within 40 of them,
the fixed-point designer having been split in two to keep its frame within the core's 512 bytes. The tests are
`catenae_tests_svf --gtest_filter='svf_fixed*'`, whose tables these are; the emulated legs run a
smaller grid of each.

**1. The kernel** (choice F's condition). A steady scenario is 1,000 blocks of 64 stereo frames
through a Butterworth low-pass at 0.1 of the rate, its input half its format's full scale. The
figure is the count divided by 64,000 frames, two channels and the sections: instructions a
frame, a channel and a section. Beside it, `butterworth<S, 2, 4>`, whose two sections are
`recursive_q15` and `recursive_q31`, and the `float` stage:

| Core | q15, 1 | 2 | 4 | q31 and Q4.27, 1 | 2 | 4 | `biquad` q15 | `biquad` q31 | `float`, 1 | 2 | 4 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| M4, soft float | 210 | 206 | 228 | 222 | 215 | 227 | 34 | 145 | 685 | 623 | 593 |
| M4F | 214 | 212 | 240 | 221 | 218 | 240 | 35 | 145 | 29 | 20 | 17 |
| M33 | 207 | 217 | 239 | 230 | 221 | 245 | 35 | 148 | 29 | 20 | 17 |
| M55 | 215 | 221 | 254 | 237 | 225 | 250 | 37 | 145 | 27 | 23 | 17 |
| Hexagon | 77 | 79 | 80 | 78 | 79 | 80 | 21 | 35 | 16 | 14 | 14 |
| x86-64 host | 172 | 175 | 191 | 181 | 179 | 191 | 31 | 74 | 42 | 31 | 26 |

Q4.27's counts and checksums are q31's at every section count, since the kernel is one and the two
formats' shifts are the same 24 bits; q15's, on the 64-bit kernel measured here before P1, are
within a tenth of q31's, its 40 bits changing the shifts and not the work. On the Cortex-M cores the fixed stage is six to seven times `biquad` in
q15 and 1.5 to 1.7 times it in q31; a third of the `float` stage in software float, and 7 to 15
times it where there is a floating-point unit. On Hexagon it is 2.2 to 2.3 times `biquad` in q31 and
five or six times `float`.

**Its ramp.** A ramp scenario sets the design to the low-pass at 0.05 and at 0.1 by turns before
each block, over a ramp of 128 frames, so that every frame ramps. What a ramp adds, a frame and a
section, its row and reciprocal made once for both channels (the ramp's count less the steady
one's, divided by 64,000 frames and the sections):

| Core | q15, 1 | 2 | 4 | q31, 1 | 2 | 4 | `float`, 1 | 2 | 4 |
|---|---|---|---|---|---|---|---|---|---|
| M4, soft float | 162 | 277 | 188 | 156 | 260 | 183 | 728 | 706 | 718 |
| M4F | 148 | 265 | 184 | 165 | 252 | 183 | 31 | 31 | 52 |
| M33 | 166 | 269 | 189 | 147 | 262 | 176 | 29 | 32 | 44 |
| M55 | 165 | 299 | 218 | 149 | 263 | 218 | 33 | 31 | 56 |
| Hexagon | 62 | 56 | 94 | 62 | 56 | 94 | 23 | 11 | 8 |
| x86-64 host | 160 | 201 | 174 | 155 | 204 | 175 | 50 | 41 | 44 |

**2. The count.** Each `callmax_design_svf_count_` scenario is one q31 `make()`, the float design
included, of the card's three examples: a low-pass at 0.01 of Q 0.7071 (its practical tail 341
frames), at 0.01 of Q 20 (9,049) and at 1e-4 of Q 100 (4,512,891). Beside them, the largest call
of `callmax_design_svf_q31` (a low-pass of one section, a peak of two and a low-pass of four at
0.001, 0.05 and 0.2, and a bell and a morph) and of the same set in `float`. A frame of the count
is the lowest's count less the short one's, over the frames between them:

| Core | short, 341 frames | sharp, 9,049 | lowest, 4,512,891 | a frame, lowest | the q31 set's largest call | the float set's |
|---|---|---|---|---|---|---|
| M4, soft float | 609,708 | 9,014,441 | 4,351,249,328 | 964 | 572,173,240 | 856,068 |
| M4F | 47,697 | 731,262 | 354,308,979 | 79 | 47,831,251 | 50,158 |
| M33 | 47,993 | 740,248 | 358,822,153 | 80 | 48,686,083 | 50,002 |
| M55 | 49,862 | 777,216 | 376,874,494 | 84 | 49,408,219 | 51,065 |
| Hexagon | 31,843 | 336,351 | 157,987,353 | 35 | 18,857,683 | 36,069 |

A fixed design's `make()` is its count: the q31 set's largest call is 48 million instructions on
the Cortex-M cores with a floating-point unit, where the `float` set's is 50,000. 10.5 said a dozen
operations a frame and a millisecond's work for the sharp design; it now says what was counted.
10.11 counts `make()` again with the residue's responses beside the count.

**3. The reciprocal.** The `jump` scenarios ramp in q31 toward the low-pass at 0.02 and at 0.2 by
turns, each ramp redirected half way, so that `g` runs, after the first blocks, between 0.284 and
0.505 and moves by 0.0035 a frame. A section's divisor then moves by more than 2^-8 of itself a frame where its `k`
is above 1, and takes the quotient, and by less where it is below, and takes the two steps:
every section at one, the first of two (`k` 1.85; the second's is 0.77) and the first three of
four (the fourth's is 0.39). What the quotient costs more than the two steps, a frame of a
section that takes it (the jump's count less the ramp's, over 64,000 frames, the sections and
that share):

| Core | 1 section, every one | 2, the first | 4, the first three |
|---|---|---|---|
| M4, soft float | +30 | +30 | +30 |
| M4F | +29 | +30 | +30 |
| M33 | +28 | +30 | +29 |
| M55 | +29 | +25 | +22 |
| Hexagon | +116 | +116 | +114 |
| x86-64 host | -33 | -34 | -34 |

On every core but the M55 the three section counts agree, which checks the shares; the M55's
fall to 22 at four sections. On the Cortex-M cores the quotient is a
call to the runtime's 64-bit division (`__aeabi_uldivmod`), and Hexagon has no divide
instruction; on x86-64 it is one instruction, whose latency a count does not weigh. In 10.4's
random ramps the two steps were taken on 97 % of the frames. The code they add is the test and a
second call of `svf_newton`, which the quotient's path calls once.

**4. The steps, the saturation and zero input**, in q15, q31 and Q4.27, over grids wider than the
model's:

- *A step settles on its input exactly* (`svf_fixed_formats/*.AStepSettlesOnItsInputExactly`,
  CAT-SVF-024). Low-passes at 1e-4, 1e-3, 0.01, 0.1, 0.3 and 0.45 of the rate, at Q 0.5, 0.7071,
  1, 4 and 20 and as the Butterworth of order 8, each given eight steps (full scale either way,
  the last bit either way, 327, -7345 and two random levels), each held for the design's tail:
  every one settles on its input's own value in every format. So 1e-4, the fixed formats' lowest
  corner, is the lowest frequency each holds by its steps.
- *A saturated stage comes back* (`ASaturatedStageComesBackToRest`, CAT-SVF-027). Thirteen
  designs from 1e-4 at Q 0.5 to 0.49 at Q 100, refused ones among them, each as a low-pass,
  high-pass, band-pass and peak, driven into the limit and then given zero input: each reaches an
  output of 0 that stays, in at most 0.35 of the frames its poles take to decay from the limit in
  q15 and 0.56 in q31 and Q4.27 (a high-pass at 1e-4 and Q 0.5, both).
- *After its tail the output from zero input is its residue*
  (`AfterItsTailTheOutputFromZeroInputIsItsResidue`, CAT-SVF-025). Eight designs, from a
  low-pass at 1e-4 to a high-pass at 0.49, a notch at Q 64 and an all-pass among them, after
  full-scale noise: each design's residue is 0 in every format, and its output for the tail and as
  long again after it is 0.

**5. The accepted set** is 10.5's tables from the stage's own `make()`, and no accepted design of
one section comes nearer the limit on its worst input than 0.979 of it; 10.5 gives both, with
their tests.

**What the maintainer reads.** Choice F's condition: q15 at 206 to 254 instructions a frame, a
channel and a section on the Cortex-M cores, against 34 to 37 for `biquad`'s q15 (section 16's
fourth item). The count's cost in software float, 964 instructions a frame a section and 4.35
billion at the lowest corner, against which 10.5's answer is a design made ahead and given to
`from_table()`. Whether the two Newton steps are worth their code, at the savings above (section
16's last item). And one refusal the model did not have: mixes whose weighted sum the output's
sum cannot hold exactly (10.3), which no response within its bounds reaches. He read it on
2026-12-07; section 15 has his answers, P1 to P4.


### 10.10 q15 on 32-bit states (P1)

The maintainer asked, before he chooses q15's states (P1, section 15), for a q15 kernel of 32-bit
states measured at 4 to 8 bits above full scale (H). `docs/sketches/svf/q15_32/` was that sketch,
throwaway evidence as the model is, removed once P1 was decided; it stands at commit 4bdf6f0
(`git worktree add DIR 4bdf6f0`). It was 10.3's kernel with the word 2^31 in place of 2^63, words
Q5.26, `a1` and `a2` Q1.30, every rounding half up, the states saturating at 180/256 of the word
and the joint at 64/256 of it, `v2` clamped to the word; its ramp is the stage's own (10.7, the two
Newton steps). A state holds 16 - H bits below the sample's last, so its limits are 180 2^H / 256
and 64 2^H / 256 full scales: H 8 has the 64-bit kernel's limits with 8 bits below the sample where
that has 40. A model of it on `model.py`'s `Fixed` measures what 10.3 to 10.6 measured; a host
battery runs `tests/test_svf_fixed.cpp`'s procedures at each H; the C++ kernel is the model's, bit
for bit, in 45 runs, 16 of them saturating. Its `README.md` has every command; those below run in
that commit's `docs/sketches/svf/q15_32`, `B` being the battery `measure_q15_32.sh host` builds.

**Cost does not depend on H.** The code differs only in its shifts' amounts. Instructions a
frame, a channel and a section, net of the harness, by `docs/sketches/svf/measure_q15_32.sh cores
PLUGIN`, which counts `svf_main.cpp`'s q15 scenarios with the 32-bit stage in the library's place:

| Core | 32-bit, steady (1, 2, 4 sections) | 32-bit, ramp | 64-bit q15, steady | 64-bit q15, ramp | `biquad` q15 |
|---|---|---|---|---|---|
| M4, soft float | 91, 95, 96 | 182, 200, 192 | 203, 202, 226 | 284, 341, 320 | 30.5 |
| M4F | 93, 98, 96 | 180, 200, 193 | 207, 209, 238 | 281, 341, 330 | 31.5 |
| M33 | 93, 98, 96 | 180, 204, 198 | 200, 214, 237 | 283, 348, 331 | 31.5 |
| M55 | 94, 98, 97 | 183, 208, 203 | 210, 218, 252 | 292, 367, 361 | 34.5 |

The 32-bit kernel costs 0.41 to 0.47 of the 64-bit one steady and 0.56 to 0.64 ramping, and three
times `biquad`'s q15. It is not tuned: its clamps compile to pairs of compares and `v2` stays
64-bit into a 64 x 64 product.

**What H buys and costs.** Each row from 1e-3 of the rate up settles a step exactly at every H
but 7 and 8, which miss by a bit at 1e-3; at 1e-4 no H settles every row exactly, the worst miss
1 bit at H 4, 6 at H 6 and 15 at H 8 (`$B steps`). Per response, the lowest corner of 12 from
1e-4 to 0.4 above which each step settles and zero input after noise comes to 0 (`$B lowest`):

| Response | H 4 | H 5 | H 6 | H 7 | H 8 |
|---|---|---|---|---|---|
| low-pass, Q 0.7071 | 2e-4 | 5e-4 | 1e-3 | 2e-3 | 5e-3 |
| high-pass and band-pass, Q 0.7071 | 1e-4 | 2e-4 | 5e-4 | 1e-3 | 2e-3 |
| peak, Q 0.7071 | 2e-4 | 5e-4 | 1e-3 | 2e-3 | 5e-3 |
| all-pass, Q 0.7071 | 5e-4 | 5e-4 | 1e-3 | 2e-3 | 5e-3 |
| bell, Q 1 | 5e-4 | 1e-3 | 2e-3 | 5e-3 | 5e-3 |
| low shelf, Q 0.7071 | 5e-3 | 0.01 | 0.01 | 0.02 | 0.05 |
| high shelf, Q 0.7071 | 1e-3 | 2e-3 | 5e-3 | 5e-3 | 0.01 |

The notch's, and each response's at Q 10, are at or below the low-pass's. Below its corner a
design settles within a few of the sample's last bits and rests on as many: at H 6 at most 15 off
and 22 at rest, a low shelf's. After full-scale noise the output from zero input
is 1 bit at 1e-4 at every H and 0 elsewhere to H 7; at H 8 a low-pass at 0.01 and Q 100, a
band-pass at 0.1 and Q 100 and a peak at 0.1 and Q 64 cycle over three values a bit apart
(`$B zero`). Driven into saturation
over 52 designs, those that come back take at most 0.81 (H 4) to 0.94 (H 8) of the decay from the
limit; 1 does not come back at H 4, 8 at H 5, 10 at H 6, 14 at H 7 and 33 at H 8, and at H 5 to 7
those that cycle are at Q 100, which the count at that H refuses, while at H 8 a peak at 0.01 and
Q 100 that it accepts cycles over 11 values (`$B saturation`). 10.6's residue bound is under half
a bit for 47 of its 114 designs at H 4, 30 at H 6 and 14 at H 8, where the 64-bit kernel's is for
all 114 (`python3 q15_32.py residue`): in the state's last bit it is the same, and the 64-bit
kernel's 40 bits below the sample are what hide it. Against a double model of the words the error
is the 64-bit kernel's, -100.1 to -101.2 dBFS, at H 4 to 6, and -97.0 at H 7 and -95.7 at H 8 at
worst, at 1e-4 (`python3 q15_32.py error`).

**The accepted set** (`python3 q15_32.py accepted`). The limits are 11.25 and 4 full scales at H 4,
22.5 and 8 at H 5, 45 and 16 at H 6, 90 and 32 at H 7, and the 64-bit kernel's 180 and 64 at H 8,
whose set is 10.5's, row for row. The largest Q accepted at one section:

| H | 0.01 | 0.1 | 0.2 | 0.25 | 0.3 | 0.35 | 0.4 | 0.45 | 0.48 | 0.49 |
|---|---|---|---|---|---|---|---|---|---|---|
| 4 | 8 | 8 | 6 | 4 | 4 | 2 | 2 | 1 | 0 | 0 |
| 5 | 15 | 15 | 10 | 10 | 10 | 6 | 4 | 2 | 1 | 0 |
| 6 | 30 | 30 | 25 | 20 | 20 | 15 | 10 | 4 | 2 | 1 |
| 7 | 70 | 60 | 50 | 40 | 40 | 30 | 20 | 10 | 4 | 2 |
| 8 | 100 | 100 | 100 | 80 | 80 | 60 | 40 | 20 | 8 | 4 |

At H 6 a bell of +24 dB is accepted to Q 8 at 0.01 and 0.1, 4 at 0.25 and 2 at 0.4, where the
64-bit kernel takes 25, 25, 20 and 10; four sections of a peak to a resonance of 0.8, 0.8, 0.7 and
0 at those corners.

**The split proposed: H 6**, 6 bits above full scale and 10 below the sample, if q15 takes 32-bit
states. Cost being the same at every H, H trades the accepted set against the low frequencies. At
H 6 the error is still the 64-bit kernel's, steps settle exactly from 1e-3 of the rate, no
cycle at rest appears in any grid, and the only cycles after saturation are at Q 100, which its
count refuses. H 7 loses a bit at 1e-3 and 3 dB of error at 1e-4, and is the 9 bits below the
sample at which the audit saw limit cycles at Q 64; H 8 cycles inside its own accepted set. H 5
and H 4 halve the accepted set again, each to bring the lowest corners down a step of the grid.

What it would change, against the 64-bit q15 that is built: about half the instructions; Q to 30
at one section where that takes 100, and the smaller sets above; and four promises restated for
q15, a step exact (CAT-SVF-024) and a residue of 0 after noise (025) from a lowest corner per
response, the table above's H 6 column, below which each is a stated number of bits; the residue
bound stated where it is not under half a bit; and the return from saturation (027) for the
designs its count accepts. A design needing a Q of 100, or a corner below the table's, is a q31
stage's, at the 64-bit kernel's cost, which is what q15 on the 64-bit kernel costs now.


### 10.11 q15 on 32-bit states: what is built

The maintainer chose 10.10's proposal (P1, section 15): q15 runs on 32-bit states at H 6, and the
64-bit q15 goes. Below a response's lowest corner `make()` still accepts the design, and the card,
the requirements and `flush_residue()` say what it does there (P5). This section is what pull
request 2 builds from those two answers.

**The kernel.** 10.3's frame over an int32 state, its word 2^31: a q15 sample is taken up 10 bits,
so a state's full scale is 2^25, 6 bits under the word's top, and the output is the sum rounded
36 bits down. The limits are the 64-bit kernel's as parts of the word, 180/256 for a state and
64/256 for a joint, which are 45 and 16 full scales at H 6; so 10.3's bounds on each node hold as
they stand, `v3` within 61 full scales, `v1` within 60.4 and `v2` clamped to the word. Every
product is int32 x int32 and every sum is exact in an int64: `v1`'s within 2^61 by the limits,
the audit's check unchanged, and the output's below 2^63 by the same test of the mixes,
`64 |m0| + 242 |m1| + 256 |m2|` below 2^40 in the words, its units 2^23 where the 64-bit kernel's
are 2^55. No limb sum is needed. q31 and Q4.27 keep the 64-bit kernel; the words, the ramp and the
reciprocal are the same in all three formats.

**The count** is 10.5's against each format's limits: 45 and 16 full scales in q15, 180 and 64 in
q31 and Q4.27. q15's accepted set is then 10.10's H 6 row: Q to 30 at one section at 0.01 and 0.1,
a bell of +24 dB to Q 8.

**The residue.** 10.6's bound is of where the states can rest in their own last bit, through the
sums of the norms of the transition's powers. Ten bits below the sample it is not under half the
sample's last bit for 84 of its 114 designs (10.10), where the output was seen to rest on at most
22. The bound built instead, in every fixed format, is of the output, from each rounding the
kernel makes. A frame rounds `v1` and `g v1` to a state's last bit, and each joint rounds what it
hands on; each is off by at most half that bit. Between its roundings the kernel is linear, so
the output from zero input is what the states held when the input stopped, run through the exact
filter, plus each rounding error run through the filter from where it is made. Its rest is then
at most

    B = sum over sections s:  1/2 |h(v1 of s -> y)|_1 + 1/2 |h(g v1 of s -> y)|_1
        + sum over joints j:   1/2 |h(input of section j + 1 -> y)|_1

in a state's last bit, with `h` the impulse response from that node to the output through the
sections after it. `make()` runs these responses in `float` from the words over the practical
tail, as the count runs the input's, and takes a part in 1,024 more: two responses for one
section, 7 section-frames a frame for two and 26 for four, beside the count's 1, 2 and 4.

**The exact tail** becomes the frames in which every state falls from its limit to a 1,024th of the
sample's last bit, by 7.2's recurrence: 21.1 nepers in q15 and 33.6 in q31 and Q4.27, where 10.6's
was 43.3 less the logarithm of the level. What the states then hold gives the output at most L,
through each section's `c` and `d` of 7.1. `flush_residue()` is the most the output's integer can
then be, `floor((B (1 + 2^-10) + L) / 2^below + 1/2)` of the sample's last bit, in the format's
units; 0 where that is 0.

Measured by the sketch at H 6 (`$B rest`, the exact form above against the product of each
section's own sums with the later sections' gains, and the largest output at rest after four
seeds of full-scale noise), the bound holds in every design. In the sample's last bit at 1e-4 it
is 4.2 and 3.7 for a low-pass and a high-pass at Q 0.7071, 118.8 at Q 30, 9.0 for an all-pass,
59.0 for a bell of +24 dB and 28.2 for a high shelf, against rests of 1, 2, 2, 4, 5 and 15; a low
shelf's 56.1 at 2e-4 against 22. It scales as the corner's reciprocal, so at 1e-3 it is about a
tenth of those; at 0.01 it is under half a bit but at Q 30 and for the bell and the low shelf of
+24 dB, and at 0.1 it is under half a bit in every design the count accepts. The product form is
as tight at one section and about ten times looser for four of an all-pass, which is why the
exact one is built. In q31 and Q4.27, 14 bits further down, the same designs give at most 0.05 of
the sample's last bit, Q 100 among them, so their residue is 0 at all 114 where 10.6's left seven
at up to 7.9.

**What the battery and the requirements say of q15.** From each response's lowest corner, 10.10's
H 6 column, to 0.45, a step settles exactly (CAT-SVF-024) and zero input after noise comes to 0
(CAT-SVF-025). Below that corner they state what the sketch measured (`$B lowest`):

| Response | Lowest corner | Below it: a step's miss, the rest after noise | B at 1e-4, Q 0.7071 |
|---|---|---|---|
| low-pass, Q 0.7071 | 1e-3 | 2, 2 | 4.2 |
| low-pass, Q 10 | 5e-4 | 2, 2 | |
| high-pass | 5e-4 | 2, 2 | 3.7 |
| band-pass | 5e-4 | 2, 1 | 3.2 |
| peak | 1e-3 | 4, 3 | 6.7 |
| notch, Q 0.7071 | 5e-4 | 2, 1 | 4.5 |
| all-pass, Q 0.7071 | 1e-3 | 4, 2 | 9.0 |
| bell, +24 dB, Q 1 | 2e-3 | 6, 3 | 59.0 |
| low shelf, +24 dB | 0.01 | 15, 22 | 56.1, at 2e-4 |
| high shelf, +24 dB | 5e-3 | 7, 15 | 28.2 |

Each in the sample's last bit; the high-pass's and band-pass's rows hold at Q 0.7071 and 10, the
bell's at Q 1. The library's battery measures them again, with its own `flush_residue()`, and the
requirements quote its figures. The error against a double
model of the words is 10.10's at H 6, -100.1 to -101.2 dBFS (CAT-SVF-022, whose reason changes to
10 bits below the sample). The states saturate at 45 full scales and the joint at 16 (026), and
the return from saturation (027) is to 0 from a response's lowest corner and to within the
residue below it, for the designs q15's count accepts: of the ten at H 6 that the sketch saw not
come back to 0, seven hold 2 or 3 of the last bit at 1e-4, below their corners, and three cycle
over three values at Q 100, which the count refuses. The shape (021) says a q15 stage
holds two int32 states a section a channel.

**As built**, the library's battery measured them again
(`build/tests/catenae_tests_svf --gtest_filter='svf_fixed*'`).
The lowest corners are the sketch's, and a notch and an all-pass at Q 10 have none, settling and
resting at 0 from 1e-4. Below them a step misses by, and the output rests at, at most 2 and 1 of the
sample's last bit for a low-pass, 2 and 2 for a high-pass, a band-pass and a notch, 4 and 3 for a
peak, 4 and 4 for an all-pass, 6 and 2 for a bell, 12 and 13 for a high shelf and 15 and 19 for a
low shelf (CAT-SVF-030). Over 147 designs the residue `make()` reports is the floor of B as a
double computes it from the words, with the half added, or one more: 0 in q31 and Q4.27 at every
design, and in q15 0 from 0.1 of the rate and 3 to 348 at 1e-4, where it is 4 for a low-pass at Q
0.7071, 119 at Q 30, 238 for a peak at Q 30 and 348 for a low-pass of four sections at resonance
0.9 (CAT-SVF-DESIGN-030). The error against a double model of the words is -100.1 to -101.1 dB of 1
(CAT-SVF-022), and on the worst input of the largest Q accepted at one section the states reach
44.2 full scales of 45, at 0.49 and Q 1 (CAT-SVF-DESIGN-027).

**What it costs, as built.** Bench run 47764007144 at `5bc387b` counted the ratchet's q15 scenarios
on the 32-bit kernel as 10.9 says, its counts copied from the run's `measured-<key>.json` artifacts
and baselined (`bench/README.md`). Instructions a frame, a channel and a section, counted as 10.9's
first table is, and what a ramp adds a frame and a section, as its second is:

| Core | q15, 1 | 2 | 4 | a ramp adds, 1 | 2 | 4 |
|---|---|---|---|---|---|---|
| M4, soft float | 117 | 112 | 112 | 173 | 234 | 199 |
| M4F | 119 | 113 | 113 | 169 | 235 | 206 |
| M33 | 119 | 113 | 113 | 174 | 230 | 206 |
| M55 | 125 | 124 | 122 | 177 | 223 | 215 |
| Hexagon | 34 | 33 | 32 | 58 | 62 | 94 |
| x86-64 host | 89 | 78 | 75 | 146 | 177 | 173 |

Steady it is 0.47 to 0.58 of the 64-bit q15 10.9 counted on the Cortex-M cores, 0.40 to 0.44 on
Hexagon, and 3.2 to 3.4 times `biquad`'s q15 on the Cortex-M cores; what a ramp adds is 0.75 to 1.14
of what it added on the 64-bit kernel, its row and reciprocal the same work in either.

`make()` runs the residue's responses beside the count, over the same practical tail. Counted as
10.9's count is, by the same run:

| Core | short, 341 frames | sharp, 9,049 | lowest, 4,512,891 | a frame, lowest | the q31 set's largest call |
|---|---|---|---|---|---|
| M4, soft float | 1,178,331 | 24,068,520 | 11,845,300,972 | 2,625 | 3,840,698,276 |
| M4F | 91,191 | 1,876,377 | 925,190,948 | 205 | 303,428,768 |
| M33 | 91,468 | 1,885,344 | 929,704,103 | 206 | 304,283,575 |
| M55 | 93,349 | 1,922,324 | 947,756,456 | 210 | 305,005,678 |
| Hexagon | 48,516 | 771,008 | 374,606,426 | 83 | 137,524,556 |

A frame of the lowest design is 2.4 to 2.7 times 10.9's, the count's one response and the residue's
two for its one section, and the q31 set's largest call 6.2 to 7.3 times, the responses of four
sections being 26 section-frames a frame beside the count's 4: on the M33 304 million instructions,
where the count alone was 48.7 million. In q31 and Q4.27 the residue they bound is 0 at every design
measured above; the maintainer kept them there (P7).

What this leaves the later pull requests: none of it. The C ABI's q15 rows and the pages are
pull request 3's, as they were.

## 11. The requirements

Two StrictDoc documents, `requirements/svf_design.sdoc` and `requirements/svf.sdoc`, each
requirement one promise or one limit, a WHEN and a THEN with its reason, its `KIND` written,
cited from tests by `// @relation(CAT-..., scope=function)`. The statements below are their
content; the documents word them. `P` is a promise and `L` a limit.

### 11.1 `CAT-SVF-DESIGN`

| Id | Kind | Statement | PR |
|---|---|---|---|
| 001 | P | Each of the ten responses at one section is its row by section 3.1: the stage's impulse response is the transfer function of 2.1 within a stated rounding. | 1 |
| 002 | P | The eight responses the cookbook has give `biquad_design`'s five coefficients at the same frequency, Q and gain, within a stated rounding. | 1 |
| 003 | P | `svf` and `biquad` of one cookbook design agree on noise to a stated SNR. | 1 |
| 004 | P | A low-pass and a high-pass of two and four sections at resonance 0 are -3.0103 dB at the cutoff. | 1 |
| 005 | P | The sections of a cascade are in 3.2's order with 3.2's Qs, and the last section's `k` is by its rule and its floor. | 1 |
| 006 | L | A cascade of the other responses is what 3.2 says of it: a band-pass's peak of -3.01 dB, a `peak`'s of +9.0 and +21.1 dB, a resonance past the floor changing nothing. | 1 |
| 007 | P | The morph is 3.3: at each stop the named response's mixes, between two the linear blend. | 1 |
| 008 | L | The morph's level between two stops is 3.3's figures. | 1 |
| 009 | P | `make()` refuses each case of 5.2 with the status it lists. | 1 |
| 010 | P | `make()` reads no member its response does not: a NaN there changes nothing. | 1 |
| 011 | P | `make()` accepts the bounds of 5.2 themselves, at every section count. | 1 |
| 012 | P | Every design `make()` accepts has words whose damping, computed exactly in the test, is above 0 and within an eighth of `2 k a2`. | 1 |
| 013 | P | A `float` design's row is the `double` design's within a stated bound across the frequencies. | 1 |
| 014 | P | An image that links `svf_design<float, 4>::make()` and a `float` stage links no software double (the link gate). | 1 |
| 015 | P | The nominal latency is the group delay at the response's reference (section 6's table), against a numeric derivative of the phase. | 1 |
| 016 | L | A nominal latency can be below 0: the three designs of section 6. | 1 |
| 017 | P | The deviation is section 6's definition, and against a dense search under the same band rule is under by no more than a pinned margin. | 1 |
| 018 | P | A `float` design's deviation and the `double` design's agree within a stated bound, a Butterworth's among them. | 1 |
| 019 | P | Each tail is never shorter than the frames the stage's own kernel, run in `S` from its largest states, takes to come within the residue; nor than the count over the words' transition. | 1 |
| 020 | P | `from_table(d.rows(), d.numbers(), d.ramp_frames())` is `d`, bit for bit, for a design `make()` gave. | 1 |
| 021 | P | `from_table()` refuses a word that is not finite, a `g` or `k` outside its bounds, and words whose damping fails 5.2: in a constant it does not compile, at run time `check::table_rejected`. | 1 |
| 022 | L | A tail is longer than the counted one by no more than a pinned factor. | 1 |
| 023 | P | A tail that does not fit `size_t` is its largest value. | 1 |
| 024 | P | The spec and the design have a `constexpr` setter for each member and are aggregates or trivially copyable as CAT-STAGE-015 asks. | 1 |
| 025 | P | The frequency bounds are what their tests print: at each, the stated gain and SNR hold. | 1 |
| 026 | P | In fixed point the exact mixes are exact, `-k` is the `k` word's negation and a high shelf's `m2` is 1 less its `m0`: a high-pass's output from a constant input is 0 and a low-pass's and a high shelf's settled values are the input. | 2 |
| 027 | P | In fixed point `make()` refuses a design whose counted sums pass 10.5's limits, and no design it accepts saturates a state or a joint on that design's own worst input, in the stage. | 2 |
| 028 | L | The accepted set is 10.5's tables. | 2 |
| 029 | P | The reciprocal is within its stated bound of the exact quotient over the words' ranges. | 2 |

### 11.2 `CAT-SVF`

| Id | Kind | Statement | PR |
|---|---|---|---|
| 001 | P | The steady stage meets the stage contract: the generic harness (reset ignores storage, counts exact, the arrival numbers, chunking bit-exact) in every format it runs in. | 1 |
| 002 | P | A frame is section 2.1's kernel: against a reference written in the test, bit for bit with contraction off. | 1 |
| 003 | P | Channels are independent. | 1 |
| 004 | P | A cascade is its sections in series. | 1 |
| 005 | P | The settled gain of a low-pass from a step is within the stated bound of unity down to the format's lowest frequency, at 0, -40 and -80 dBFS; the same table for `biquad` is printed beside it. | 1 |
| 006 | L | A `float` stage's dead band is 2.2's table: a tone under a DC, by level and corner. | 1 |
| 007 | P | A design set between calls is ramped to by 8.1: each frame's words are `goal - step * remaining`, `g` and `k` not below their floor, against a reference that holds the formula. | 1 |
| 008 | P | The ramp's last frame and every frame after apply the new design exactly: the output from then on is bit for bit that of a stage whose state was copied at that frame and whose design never moved. | 1 |
| 009 | P | A ramp of 0 frames jumps. | 1 |
| 010 | P | A state whose row holds a word that is not finite jumps. | 1 |
| 011 | P | A ramp starts in the first call of at least one frame after the design changed; a call of no frames changes nothing. | 1 |
| 012 | P | A ramping stage is chunk-invariant: any split of the frames, a split inside the ramp and a design set mid-ramp included, gives the same bits. | 1 |
| 013 | P | With zero input and a new design every frame, `ic1^2 + ic2^2` does not grow past a stated rounding. | 1 |
| 014 | L | A redesign's transient is measured: the largest output step for a ramp of 0, of one corner period and of ten, beside `biquad`'s for the same pair. | 1 |
| 015 | L | The states under the hardest sequences of 8.4 are its three figures; no bound is claimed. | 1 |
| 016 | P | After `tail_frames()` of zero input a steady stage's output is within `flush_residue()`, with the thread's flush-to-zero on and with it off. | 1 |
| 017 | L | A stage flushed mid-ramp can take longer than its reported tail, and `ramp_frames` more is enough (7.3). | 1 |
| 018 | P | A non-finite input stays until `reset()`. | 1 |
| 019 | P | At audit, a thread that does not flush subnormals where the build says it does reaches `check::flush_to_zero` on a call. | 1 |
| 020 | P | `svf` has `design_type`, `design()`, `set_design()` and a static `make()` that is the designer's (CAT-STAGE-014, 017). | 1 |
| 021 | P | `svf<q31, 2>` meets the stage contract's shape; until pull request 2 its `make()` returns `unsupported` and its `run()` does not compile. | 1 |
| 022 | P | In fixed point the stage is the double model of its own rounded words within the stated floor, in each format. | 2 |
| 023 | L | In fixed point the stage against the ideal design is within the stated figure, which is the words'. | 2 |
| 024 | P | In fixed point a low-pass settles from a step on the input's own value, down to the lowest frequency. | 2 |
| 025 | P | In fixed point the output from zero input is within `flush_residue()` after the reported tail and stays there, from any history the test can make. | 2 |
| 026 | P | In fixed point the two states saturate at 180 full scales, a joint at 64 and the output at the sample, and at audit no node leaves its word. | 2 |
| 027 | P | In fixed point a stage driven into saturation returns to rest on zero input. | 2 |
| 028 | P | In fixed point the ramp's words are 10.7's, and its last frame the design's. | 2 |
| 029 | P | In fixed point the reciprocal is within its stated bound on every frame of a ramp. | 2 |

The pull request named is the one that first cites the requirement with a passing test; one
that says "every format" or "each format" gains the fixed-point formats' tests in the second.
Numbers "stated" are filled in by the pull request that measures them. A limit's table is the
requirement's own: a card is at most 60 lines, so it names each limit in a line and links the
requirement that holds the table and the test that prints it.


## 12. The battery

`tests/test_svf_design.cpp` and `tests/test_svf.cpp`, in an image of their own,
`catenae_tests_svf`, as the converters' and the analyzers' are (the M55's code and ITCM bound
each image), listed in `tests/CMakeLists.txt` and found by waf's glob. `CATENAE_TEST_EMULATED`
thins the grids under QEMU as it does elsewhere. Also:

- `tests/test_designs.cpp`: `svf<float, 2>`, `svf<double, 1, 4>` and `svf<q31, 1>` in
  `all_have_the_surface<...>`, which is of stages; a `with_...` constant block for
  `svf_spec<float>` and for `svf_design<float, 2>`'s `with_ramp_frames`; and
  `make_is_the_designers<svf<float, 2, 1>>(good, bad)`.
- `tests/compile_fail/svf_table_undamped.cpp` (a table with `k` of 0; expects `check_failed`), and
  until pull request 2 `svf_fixed_run.cpp` (a q31 stage's `run`; expects the `static_assert`'s
  words), each with its control.
- `tests/q31_traits.cpp`, in pull request 1.
- `scripts/build_site.sh` runs one image for the requirements' results; it is changed to take
  several (`CATENAE_TESTS` a list), and `docs.yml` to build and name `catenae_tests_svf` beside
  `catenae_tests`, so `svf`'s requirements show their tests' results on the site.
- The instruments are `tests/support/catenae_test/analysis.h`'s (`fit_sine`, `snr_db`). A
  reference kernel is written in the test file. The tails' oracle is the stage itself, run in
  `S`; beside it a count over the words' transition, in `double`, which is the model's
  `true_tail()` again in C++.

The generic harness runs on the steady stage: its four checks assume a stage whose behaviour is
its configuration's, and a ramp is state. The ramp's chunk invariance is a test of its own
(CAT-SVF-012).

What each test file holds, by requirement:

| Test | Requirements | How |
|---|---|---|
| `Responses`, `Morph` | DESIGN-001, 007, 008 | impulse response against 2.1's biquad run in `double`; the morph's stops, midpoints and levels |
| `Cookbook` | DESIGN-002, 003 | the five coefficients against `biquad_design`'s; `svf` and `biquad` side by side on noise, each of the eight, three frequencies, three Qs, gains of -12 and +12 |
| `Cascade` | DESIGN-004 to 006 | `fit_sine` at the cutoff; the rows' Qs; the resonance's floor; the peaks |
| `Rejects`, `Unread`, `Bounds` | DESIGN-009 to 011 | a table of specs and the status each must give |
| `Damping` | DESIGN-012 | the words' damping in exact arithmetic, over a grid and at the bounds |
| `FloatAgainstDouble` | DESIGN-013, 018, 025; SVF-005, 006 | rows across a log grid of frequencies; the settled-gain and dead-band tables, printed |
| `Latency` | DESIGN-015 to 018 | numeric derivative of the phase of 2.1's transfer function; a dense search |
| `Tails` | DESIGN-019, 022, 023; SVF-016, 017 | the stage run to its tail from its largest states, flush-to-zero on and off; the count over the transition |
| `Table` | DESIGN-020, 021 | `from_table` of a made design, and the refusals |
| `Kernel`, `Channels`, `Series` | SVF-002 to 004 | a reference in the test |
| `Harness` | SVF-001 | `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`, `chunking_is_bit_exact` |
| `Ramp`, `Lands`, `Jumps`, `Starts`, `RampChunks` | SVF-007 to 012 | a reference that holds the formula; a state copied at the landing frame |
| `Energy`, `Transient`, `HardestSequences` | SVF-013 to 015 | measured and printed, beside `biquad` |
| `NonFinite`, `FlushToZero` | SVF-018, 019 | as `biquad`'s are |
| the link gate | DESIGN-014 | `link_gate.SvfFloatDesignerHasNoSoftwareDouble` |
| the fixed-point tests | DESIGN-026 to 029; SVF-022 to 029 | pull request 2, after 10.8 |

Every number a card quotes is a line one of these prints, with the command that runs it.


## 13. The model

`docs/sketches/svf/model.py` is throwaway evidence, as `docs/sketches/config-state/` is: numpy
alone, nothing built from it, excluded from the checks. `python3 docs/sketches/svf/model.py` runs
all eight sections in about a quarter of an hour (`tails` and `stall` are most of it); a section's
name runs it alone. `model_as_audited.py` is the model the audit read, kept so that the lead's
checks of that audit, `audit_checks.py`, still run.

| Section | What it shows | Where it is used |
|---|---|---|
| `responses` | the kernel is its transfer function; eight responses are the cookbook's; -3.0103 dB at 1, 2 and 4 sections; what a cascade of each response is; the morph's mixes and levels; the noise the sections' order costs | 2.1, 3 |
| `words` | the damping of a float stage's words against its row's, inside the bounds and outside them | 2.2, 5.2, 7.1 |
| `tails` | section 7's bound, in `float` and in `double`, against the words' transition over 1,112 designs, and against the float kernel itself | 7.2 |
| `stall` | the level and the residue of 7.3 against a float kernel with flush-to-zero on and off; the audit's estimate | 7.3 |
| `latency` | the nominal's closed forms against a numeric derivative; the deviation's points against 400,002 | 6 |
| `ramp` | the zero-input identity; the hardest sequences against the hardest steady design; the floor; a ramp's first word | 2.2, 8 |
| `float` | `g` by one form of `tan` and by two; the settled gain of this form and of the direct form; the dead band | 2.2, 5.1 |
| `fixed` | the reciprocal, made and followed; the three formats against their words' model and the ideal; steps; zero input and its bound; saturation; the count and the accepted set; the ramp's step | 10 |

When the C++ battery holds a result the model's section is no longer the evidence for it, and
when CS is done the model stays as the sketch it is or is removed with the trial, the
maintainer's choice (O8).


## 14. The four pull requests

Each ends with its battery green on every leg, both levels, and its numbers on its cards from
the run that measured them. The scripts of `CLAUDE.md`'s list are run before each push:
`check_layout.py`, `check_guards.py`, `check_umbrella.py`, `check_detail.py`,
`check_requirements.py`, `check_budgets.py`, `check_suppressions.py`, `scripts/tidy.sh`,
`check_naming.py` and `check_shifts.py`.

### 14.1 The design and the stage, in `float` and `double`

In this order, each step compiling and tested before the next:

1. `include/catenae/detail/svf_kernel.h`: `svf_frame`; the row and word aliases for every
   format; the ramp's word as one inline function.
2. `include/catenae/svf_design.h`: `svf_response`, `svf_spec<S>` with its setters, `svf_numbers`,
   `svf_design<S, Sections>` with its aliases, `from_table()` and the declaration of the compiled
   designer; `svf_min_frequency`, `svf_max_frequency`; a fixed-point `make()` returning
   `unsupported`. Its card in the moved form. `expected.h`'s comment on `unsupported` (4.4).
3. `src/svf_design.cpp`: the designer for `float` and `double` (rows, the damping, latency, tails,
   the residue), found by CMake's, waf's and the amalgamation's globs.
4. **The gated image, before anything is built on a `float` designer** (choice B):
   `bench/probe/svf_float_designer_probe.cpp`, which links `svf_design<float, 4>::make()` and a
   `float` stage's ramp and nothing else; `link_gate.SvfFloatDesignerHasNoSoftwareDouble`;
   `scripts/link_gate.py`'s rule, which today puts any image that links a designer outside the
   gate, extended to admit a designer in `float`; its entries in `scripts/ceilings.py`'s `PROBES`
   and `bench/ceilings.json`. If newlib's `tanf`, `expf`, `logf`, `log1pf` or `sqrtf` brings
   software double on a core without a double-precision unit, this is where it shows, and the
   work stops for section 16's third case before fixed point is built on that designer.
5. `tests/test_svf_design.cpp`, the image `catenae_tests_svf` in `tests/CMakeLists.txt`,
   `tests/compile_fail/svf_table_undamped.cpp`.
6. `include/catenae/svf.h`: the stage, steady first, then the ramp; a fixed-point `run()` a
   `static_assert`. Its card in the moved form.
7. `tests/test_svf.cpp`; `tests/test_designs.cpp`'s three additions;
   `tests/compile_fail/svf_fixed_run.cpp`; `tests/q31_traits.cpp`'s line.
8. `requirements/svf_design.sdoc`, `requirements/svf.sdoc`; the tests' `@relation` lines;
   `scripts/build_site.sh` and `docs.yml` taking the second image (section 12).
9. `include/catenae/catenae.h` (two includes, in order); `docs/contracts/glossary.md` rows for
   *row* (a section's five numbers, never the seven), *mix* (told apart from the stage `mix`),
   *stop*, *damping* and *morph* where the pages use them in a fixed sense, and the guide's
   Glossary page with them. *Corner* is a frequency throughout; the morph's five are stops.
10. `bench/icount/design_main.cpp` gains `svf`'s `make()` in `float` and `double` and the
    designers' probe its stack; `bench/icount/svf_main.cpp` and its `catenae_add_icount` lines,
    steady and ramping at 1, 2 and 4 sections in `float`, two channels, beside `biquad`'s
    scenarios. The designer's scenario checks its design against a tolerance and not a checksum,
    a `float` design's last bits being the target's `libm`'s. The scenarios land reporting only;
    their baselines are copied from the Bench run of that commit in a second one, named in
    `bench/README.md`, with the cards' cost rows from the same run.
11. `NOTICE.md`: the trial's "Throwaway" rows for `svf` replaced by what is carried (3.2's
    spread, 3.3's morph, as ideas, with `a2b2260`); Dekker's product named in the designer's
    comment, which is a published method and not carried code.
12. The trial's `svf`, all of it: `trial/taptools/svf.h`; its tests in `test_taptools.cpp`, the
    `host` class and its test among them (T13), which are built on it; its
    scenarios in `compare_with_taptools.cpp` (the 96 `svf` rows) and its part of
    `taptools_kernels.h`; the lines in `trial/CMakeLists.txt`; in `trial/README.md` the table's
    row, the comparison's two rows, the sizes and the text of T2, T12 and T13 where they speak of
    `svf_design` and `svf_params`, with T4, T8, T11 and T14 kept and a line on where each went;
    and "three kernels" made two wherever it is written (`trial/README.md`, `CLAUDE.md`,
    `PLAN.md`). `ramp.h` stays: the trial's `delay` and `vco` use it.
13. `PLAN.md`: section 13's question on low-frequency gain answered with the measured tables;
    the CS row's first part marked done; `CLAUDE.md`'s CS paragraph and "Where things are".

Exit: 11.1's 001 to 025 and 11.2's 001 to 021 each cited by a passing test in `float` and
`double`; the gated image green on the four bare-metal legs; the measured
`svf_min_frequency<float>`; `make()`'s instruction count and stack on the design's card, from
the run that measured them.

**As built.** The figures the battery prints are the library's own, and its requirements quote
them; where one differs from the model's quoted above, the model's stays this document's evidence
and the library's is what the card states. The words' damping is within 1.73 % of the row's over
the battery's 8,982 `float` designs (the model's 1.6 %, over its own set); the deviation is under
a dense search by at most 1.92 % and over it by at most 0.47 %, over 597 designs (the model's
1.42 % over); a band-pass of Q 10 at 1e-3 of the rate deviates by 1,692.1 frames (the model's
1,665); and with noise as input and a design in turn every 7 frames the largest state is 15.6
(the model's 16.9). The damping is checked as `1 - a1 - g a2` against `k a2`, the factor 2 of
both sides dropped. On the hosted Linux leg:

```sh
build/tests/catenae_tests_svf
```

`make()`'s worst call of the design scenario's fifteen on the Cortex-M33, a low-pass of four
sections at 0.2, is 50,008 instructions in `float` and 1,625,288 in `double`, which that core
computes in software: 564 and 17 times fewer than `biquad_design`'s cookbook section. Four
sections take 884 B of stack in `float` and 1,516 B in `double`, the static worst path (Bench
run 47618714793, whose figures `bench/README.md` tabulates on every key).

### 14.2 Fixed point

1. 10.8's measurements, each a test or a bench scenario that prints its table, and this
   document's section 10 corrected where one differs, the maintainer reading it before the rest
   (it is where D47's "new design" is spent, and where choice F's condition is met or not).
2. `detail/svf_kernel.h`: the integer kernel and the reciprocal, over `detail/shift.h`, its sums
   in an accumulator of its own (10.3: `wide_accumulator`'s limbs are not the shape its products
   take).
3. `svf_design.h` and `src/svf_design.cpp`: the words, the rounding, the count, the refusals,
   the fixed tails and residue. `svf.h`: the integer ramp. `svf_fixed_run.cpp` removed and
   `make()`'s `unsupported` with it.
4. The tests of 11.1's 026 to 029 and 11.2's 022 to 029, the harness in q15, q31 and Q4.27.
5. `bench/icount/svf_main.cpp` and `design_main.cpp` gain the scenarios of q15, q31 and Q4.27,
   reported and then baselined as the first pull request's were.
6. The requirements' documents, the cards' fixed-point rows with their floors and tables,
   `PLAN.md` and `CLAUDE.md`.

Exit: every requirement cited in every format; the floors and the accepted set on the card from
the tests that print them; the counts on the soft-float M4 recorded by the leg that ran them.

### 14.3 The harness and the pages

One name for the example, the C ABI section, the notebook and the page: `filter_sweep`.

1. `bench/probe/`: a size probe and the link gate's `svf` set from a table
   (`link_gate.SvfImageHasNoSoftwareDouble`), with their entries in `scripts/ceilings.py`'s
   `PROBES` and in `bench/ceilings.json`, from the Bench run that measured them.
2. `examples/filter_sweep.cpp`: a filter whose cutoff a control thread sweeps by posting designs
   through a mailbox, the audio thread ramping to each; `catenae_add_example` inside the
   examples' threads gate, as `threads_and_clocks` is, and waf's table; it prints
   `CATENAE_EXAMPLE_DONE ok=1`, and keeps to the public surface and the shortest forms.
3. `capi/filter_sweep.cpp`, its section in `capi/catenae_manifest.h`, `capi/exports.txt`, the
   battery's and the C11 consumer's rows; `docs/contracts/c_abi.md`.
4. `notebooks/filter_sweep.ipynb`, executed: the ten responses against scipy's `freqz` of 2.1's
   biquad, a sweep's spectrogram with a ramp and without, the low-frequency gain and dead-band
   tables in `float`.
5. `guide/src/filter_sweep.md`, titled "A filter that moves", and its line in `SUMMARY.md`,
   written by a spawned agent on the Fable model (D53) from the example, the cards and the
   contract pages, within 1,700 words, its last line linking the notebook.

Exit: the ratchet and the ceilings green on their six keys; the site built with the page, the
notebook and the requirements' results.

### 14.4 A cutoff at signal rate

Not designed here. It waits on the control input of `PLAN.md` section 13, and its first act is
the measurement the CS row names: what the control channel carries (`g` itself, a frequency
through `tan` in the sample's type, or through a fit `tools/tablegen` writes), by the ratchet. The
kernel of 2.1 is already the form it needs: `g` a frame, `a1` and `a2` derived a frame, which is a
ramp frame's work, so this design leaves room for it and promises nothing of it. The bounds of
5.2 and the dead band of 2.2 are what a `g` from a signal has to stay inside.


## 15. What was decided, and what is open

**Decided by the maintainer, 2026-12-05**, five choices (O1, O3, O4, O6, O7) and one wording
(O5), and D58's words:

| | Question | Decided |
|---|---|---|
| O1 | The responses' names: Simper's, or `biquad_response`'s where the response is the same. | Simper's (`bandpass`, `bell`, `peak`), ten responses; the card's table says which cookbook response each is. |
| O3 | A bell or a shelf at two or four sections. | `make()` returns `unsupported`. |
| O4 | The type a fixed-point design is made in. | `float` (10.6). |
| O5 | D58's "closed forms". | Reworded then, and again after the audit: the nominal latency a closed form, the deviation at the points of section 6, the tails a recurrence from the stored words. |
| O6 | `svf_spec<S>` a template in the designer's type, where `biquad_spec` is one type in `double`. | A template (4.1). |
| O7 | Whether the design holds `a1` and `a2` beside the five. | It holds seven; `from_table()` takes five and derives two (4.2). |

**Decided by the maintainer, 2026-12-06**, the ten choices of the audit's record, each as that
record recommended it, and where this document carries it:

| | Choice | Here |
|---|---|---|
| A | The tails' oracle is the stage's own kernel run in `S`, not `biquad_design`'s search. | 7, 12; D58 and the CS row reworded |
| B | A gated image that links the `float` designer, in the first pull request; D36 extended to a designer in `float`. | 9, 14.1 step 4 |
| C | `k` at least 1/100 at every section count; `make()` and `from_table()` refuse words whose damping is not the row's within a stated fraction. | 2.2, 5.2, 7.1: an eighth |
| D | The decay from the stored words, by `log1p` and never through a pole radius; the exact tail counted to the level the design implies; the residue that level through the mixes. | 7.1 to 7.3 |
| E | The deviation over the grid and the points the design knows; a threshold away from the tie; the reference by response, a morph's at the corner then at DC. | 6 |
| F | q15 runs the 64-bit kernel q31 and Q4.27 share, its cost on the soft-float M4 measured before it is fixed. | 10.2, 10.8 item 1 |
| G | The two states saturate. | 10.3 |
| H | Fixed point accepts by the true worst case, the sum of magnitudes, counted in `make()`; the accepted set stated per response; mixes in Q5.26. | 10.2, 10.5 |
| I | 30 fraction bits in the fixed ramp's step. | 10.7 |
| J | A cascade's sharpest section last, the noise it costs stated. | 3.2 |

**Three things the revision found that the record did not have**, each done as the choice it
falls under intends. The maintainer read them on 2026-12-06 and kept each as it is here:

1. *The level of choice D.* The record's estimate of where the states stop, the smallest normal
   value times `1 / a1 + 1 / a2`, is exceeded tenfold at Q 1/16 and for a time near half the
   rate. 7.3's level is a bound with a proof instead; it is larger (by 30 at a low corner), so
   the exact tail is a few per cent shorter and the residue larger, 1e-33 where it was to be
   1e-35. *Kept: the proven bound.*
2. *The cost of choice H.* The record put the count at about `45 Q / (pi f)` frames a section and
   it is that: 4.5 million frames at the lowest corner and Q 100. 10.5 says what it means for a
   design made on a core without a floating-point unit, and 10.8 measures it. A closed form that
   would avoid it was tried and is too loose for a cascade to be the rule. *Kept: `make()`
   counts, and pull request 2 measures the cost before anything is fixed.*
3. *What the limits leave near half the rate.* The accepted Q falls above a quarter of the rate,
   to 20 at 0.45 and 4 at 0.49 (10.5's table). That is the filter: `ic2` there carries `g` times
   the band-pass node. More bits above the format's range would widen the table at the cost of
   bits below the sample, of which q31 has 24. *Kept: 8 bits above, the table a limit on the
   card.*

**Decided by the maintainer, 2026-12-06**, the three questions that were still open:

| | Question | Decided |
|---|---|---|
| O2 | `q` and `resonance` in one spec, each read at the section counts it applies to. | Both, as written (4.1, 3.2): `q` at one section, `resonance` at two and four. |
| O8 | The model when CS is done: kept as a sketch or removed. | Kept until pull request 2 has used it; his choice then. |
| O9 | The control input (`PLAN.md` section 13), which pull request 4 waits on. | Worked after pull request 3. The first three do not depend on it. |

**Decided by the maintainer, 2026-12-07**, on reading 10.9:

| | Question | Decided |
|---|---|---|
| P1 | Choice F's condition: q15 on the 64-bit kernel, at q31's cost. | Not yet. A q15 kernel of 32-bit states is measured first, at 4 to 8 bits above full scale, for its cost on the Cortex-M cores, its failures (steps, cycles at rest, the lowest frequency of each response) and its accepted set, in `docs/sketches/svf/` and thrown away after; this document then proposes a split and he chooses. The 64-bit q15 stays in the branch until then. |
| P2 | The count in `make()`, at the cost 10.9 measures. | Kept (10.5). A design needed cheaply on a core without a floating-point unit is made ahead and given to `from_table()`. |
| P3 | The two Newton steps of a ramp frame, against the quotient. | Kept (10.4). |
| P4 | Mixes whose weighted sum the output's sum cannot hold exactly. | Refused, by `make()` and `from_table()` (10.3). |

Pull request 2 goes on for q31 and Q4.27 meanwhile, q15's rows open on the cards and in the
requirements until P1 is decided.

**Decided by the maintainer, 2026-12-07**, on reading 10.10:

| | Question | Decided |
|---|---|---|
| P1 | q15's states: the 64-bit kernel, or 32-bit states at a headroom 10.10 measures. | 32-bit states at 6 bits above full scale and 10 below the sample (10.10's proposal); the 64-bit q15 goes. |
| P5 | What q15's `make()` does below a response's lowest corner, 10.10's table. | It accepts the design, its lowest frequency staying 1e-4 as q31's; the card and the requirements state, per response, how many bits a step misses and what it rests at below that corner, and `flush_residue()` reports the rest. |
| P6 | How pull request 2 goes up. | One pull request, q15 built on its branch beside q31 and Q4.27. |

**Decided by the maintainer, 2026-12-07**, on reading 10.11's costs:

| | Question | Decided |
|---|---|---|
| P7 | Whether `make()` in q31 and Q4.27 runs the residue's responses, at 6.2 to 7.3 times the q31 set's largest call, where the residue they bound is 0 at every design measured, or states that residue as 0. | Kept, as built: the bound is computed in every fixed format. A design needed cheaply is made ahead and given to `from_table()`, which runs neither the count nor the responses. |

Open now: what the later pull requests are to measure (section 16). 10.11 is what pull request 2
builds of P1 and P5: q15's kernel, its count, and a residue bound from the kernel's roundings that
reports a few of the sample's last bits where 10.6's gave up to four full scales at 1e-4 with 10
bits below the sample, used in all three fixed formats.


## 16. What would stop the work

Each is a place to stop and report, not to redesign in passing.

- **`float` does not hold in C++ what it holds in the model**: a design inside the bounds whose
  words fail the damping check, a settled gain off by more than the table's, a dead band wider
  than 2.2's. Then `svf_min_frequency<float>` is where it does hold, section 13's answer is
  that, and D58's premise for a float designer is weaker than stated.
- **A tail is shorter than the stage's own decay** for some design the model's grid missed, in
  either type. A tail shorter than the truth breaks a chain's flush. The battery's grid is wider
  than the model's; a failure there is fixed in the bound's derivation, not by a margin. The
  same for an output above `flush_residue()` after the tail.
- **A `float` designer cannot be kept from software double** on a core without a
  double-precision unit (a `libm` single-precision routine that calls a double one). Step 4 of
  14.1 will say, before anything rests on it; the remedy is the designer's own `tan`, `exp` and
  `log` in `float`, which is a larger change and the maintainer's to weigh.
- **The 64-bit kernel's cost in q15 on the soft-float M4 is refused** (choice F's condition).
  Then q15's column is designed again with 32-bit states and bounds for promises, before any
  fixed-point code. *10.9 measured it; P1 chose the 32-bit column 10.10 measured (10.11).*
- **The count in `make()` is refused** at the cost 10.8 measures. Then acceptance is a table
  shipped with the library or a looser closed form with a smaller accepted set, his choice of
  the two, and 10.5 is rewritten. *Kept at 10.9's cost (P2).*
- **A fixed-point state or output cycles at rest** in C++ where the model's did not, or a
  saturated stage does not come back. Either changes 10.3, and section 10 is rewritten before
  the code goes on.
- **The seeded reciprocal is taken on too few frames to be worth its code.** Then a ramp frame
  divides, D58's "without a divide a frame" holds only where 10.8 says, and its sentence says so.
  *Taken on 97 % of ramp frames, and kept (10.9, P3).*
