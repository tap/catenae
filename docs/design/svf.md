<!-- Copyright 2026 Timothy Place -->

# The state-variable filter: its design

This is the design of `svf<S, Ch, Sections>`, the stage of milestone CS, in the detail it is to be
written from. `PLAN.md` says what is decided (D56, *proposed*) and what CS's four pull requests
are; this document says how: every formula, every type, every file, every test, and what is still
the maintainer's to choose (section 15). Where the two disagree, `PLAN.md` is right and this
document is wrong.

It is a working document. When a pull request lands, what it settled moves to where the library
keeps such things (the cards, the requirements, the contract pages) and this document says so
beside it; when CS is done the document is evidence, as `docs/fit.md` is.

Each number below is the output of `docs/sketches/svf/model.py`, a numpy model of this design that
is not library code, and is quoted with the section of the model that prints it:
`python3 docs/sketches/svf/model.py <section>`. Section 13 lists the six.

Contents: 1 scope and sources; 2 the filter; 3 the responses; 4 the public surface; 5 the
designer; 6 latency; 7 tails; 8 the ramp; 9 floating point; 10 fixed point; 11 the requirements;
12 the battery; 13 the model; 14 the four pull requests, file by file; 15 what is open; 16 what
would stop the work.


## 1. Scope and sources

**In.** A recursive filter of 1, 2 or 4 second-order sections whose design may be replaced while
it runs, the stage moving to the new design over a ramp; ten responses; `float`, `double`, q15,
q31 and Q4.27; its designer; its harness rows, example, C ABI section, notebook and guide chapter.

**Out.** A cutoff that follows a signal (pull request 4, which waits on the control input of
`PLAN.md` section 13). Nonlinear or self-oscillating variants, a one-pole section, odd orders.
Oversampling (the caller's, with `oversample`). A ramp whose law is anything but linear in the
design's own numbers.

**Sources.** The filter is Simper's: A. Simper, "Solving the continuous SVF equations using
trapezoidal integration and equivalent currents" (Cytomic, 2013), whose kernel, mixes and names
sections 2 and 3 use; and V. Zavalishin, "The Art of VA Filter Design" (rev. 2.1.2, 2020),
chapters 3 and 4, for the trapezoidal integrator, its transfer function and its behaviour when its
coefficients move. The eight responses that are also the cookbook's are checked against R.
Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients", which
`biquad_design.h` already cites. The Butterworth Qs are Oppenheim and Schafer's (7.2), as
`butterworth_design`'s are. Nothing else is used.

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

This is Simper's kernel with one line rewritten: his `v2 = ic2 + a2 ic1 + a3 v3`, with `a3 = g a2`,
is `ic2 + g v1` once `v1` is known, which is one multiplication fewer and leaves `a1` and `a2`
the only derived numbers. Six multiplications, two doublings and seven additions a frame a section.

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

The model's kernel is this transfer function to 1.54e-11, the largest difference of the two
impulse responses over its grid of responses, frequencies, Qs and gains (`responses`). The battery compares the stage with `biquad` through these five.

### 2.2 What the form gives

Four properties decide the design, and each becomes a requirement.

1. **Every `g > 0`, `k > 0` is stable.** The poles are the bilinear images of the roots of
   `s^2 + k s + 1`, which are in the left half-plane for any `k > 0`. There is no pole check to
   make and no rounding that moves a pole outside: a design is refused for its range, never for
   its stability.
2. **Its gain at DC is exact, whatever `g` rounds to.** Settled on a constant input, `ic1` is
   constant, so `v1 = ic1` and then `v1 = 0`; so `v2 = ic2`, `v3 = 0`, and `v2 = v0`. The low-pass
   node is the input, the band-pass node is zero, with no cancellation among coefficients: the
   direct form's `1 + a1 + a2`, which is `g^2`-small and is what `min_frequency<float>` guards, has
   no counterpart here. In `float`, an order-2 Butterworth low-pass settles from a step within
   0.0007 dB of unity at 1e-4 of the rate at 0, -40 and -80 dBFS, where the direct form is 1.1,
   -1.0 and -3.1 dB off (`float`); in q15 and q31 a step of full scale and a step of 1 LSB both
   settle on the input exactly (`fixed`).
3. **A row part way between two rows is a filter.** `g` and `k` between two positive values are
   positive, so each frame of a ramp is a stable section. This is why the ramp moves the row and
   not a biquad's five coefficients, between two sets of which lie unstable ones.
4. **The states are the integrators' own.** `ic1` and `ic2` are twice the trapezoidal integrators'
   states, the same quantities whatever `g` is, so a design that changes does not reinterpret
   what the states hold. This is the property Zavalishin calls topology preservation, and it is
   why a jump of design is a bounded transient here. It is not a proof that an arbitrary sequence
   of designs keeps the states bounded: section 8.4 states what is measured and pinned.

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
(the first five), 8.9e-16 (the bell) and 1.1e-14 (the shelves) at the model's frequencies, Qs and
gains (`responses`). `peak` and `morph` have no cookbook counterpart and are held to their
transfer functions alone. The names are Simper's; section 15 (O1) asks whether the three that
differ from `biquad_response`'s should be the library's instead.

### 3.2 Two or four sections

The spec's `q` is not read. Section `i` of `N` takes the Butterworth Q of order `2N`,

```
N = 2:  0.54119610014619698, 1.30656296487637653
N = 4:  0.50979557910415918, 0.60134488693504529, 0.89997622313641570, 2.56291544774150610
```

in that order, so the sharpest section is last and its peak meets a signal the earlier sections
have already attenuated. The last section's `k` is then `max(k (1 - resonance), 1/100)`, with
`resonance` from 0 to 1: at 0 the cascade is the Butterworth of order `2N` for `lowpass` and
`highpass` (-3.0103 dB at its cutoff at 1, 2 and 4 sections, `responses`), and toward 1 its last
section's Q rises to 100. Every section takes the response's mixes with its own `k`.

`bell`, `low_shelf` and `high_shelf` are one section only: a cascade of them is not a bell or a
shelf of the spec's gain, and `make()` at 2 or 4 sections refuses them (section 5.2). At one
section `resonance` is not read.

### 3.3 The morph

`position` from 0 to 1 walks five corners, low-pass, band-pass, high-pass, notch and low-pass
again, each a quarter apart, and between two neighbours the mixes are their linear blend:
`p = 4 position`, `i = min(floor(p), 3)`, `t = p - i`, `m = corner[i] + t (corner[i+1] -
corner[i])`. At 0.125 the mixes are (0, 0.5, 0.5) (`responses`). It is a blend of two outputs of
one section, which the card says in those words; it is not a path through a family of designs
with a name.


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
    real          q;            ///< one section: its Q, above 0; unread at two or four
    real          resonance;    ///< two or four sections: 0 to 1; unread at one
    real          position;     ///< morph: 0 to 1; unread otherwise
    real          gain_db;      ///< bell and shelves: the gain in dB; unread otherwise
    std::uint32_t ramp_frames;  ///< frames a stage takes to reach this design from another

    constexpr svf_spec with_response(svf_response value) const noexcept;   // and one for each member
};
```

The spec is a template because **the designer works in the stage's type**: a `float` stage's spec
holds `float`, so a `float` design is made without one operation in `double`, the conversion of
its arguments included (on a core with no double-precision unit `__aeabi_d2f` is software double,
and the link gate would see it). This is the one place the surface differs from `biquad_spec`,
whose members are `double`. A fixed-point format's spec holds `float` (section 10.6, and O4).

The default spec, `svf_spec<S>{}`, is all zeros and is not a design: `make()` refuses a frequency
of 0. A spec is written by name, as every spec is:
`svf_spec<float>{}.with_response(svf_response::lowpass).with_frequency(0.01f).with_q(0.7071f)`.

### 4.2 The design

```cpp
template <typename S>
struct svf_row {                 // one section, in the kernel's words
    svf_word_t<S> g, k, m0, m1, m2;   // the row
    svf_word_t<S> a1, a2;             // derived from g and k by the designer
};

struct svf_numbers {
    float       nominal_latency;        ///< frames
    float       latency_deviation;      ///< frames
    std::size_t tail_frames;            ///< the exact tail
    std::size_t practical_tail_frames;  ///< 120 dB of decay
    float       flush_residue;          ///< the bound after the exact tail
};

template <typename S, std::size_t Sections = 1>
class svf_design {
  public:
    static expected<svf_design, status> make(const svf_spec<S>& spec) noexcept;
    static constexpr svf_design from_table(span<const std::array<svf_word_t<S>, 5>, Sections> rows,
                                           const svf_numbers& numbers, std::uint32_t ramp_frames) noexcept;

    constexpr const std::array<svf_row<S>, Sections>& rows() const noexcept;
    constexpr std::uint32_t ramp_frames() const noexcept;
    constexpr svf_design with_ramp_frames(std::uint32_t value) const noexcept;
    constexpr stage_latency latency() const noexcept;
    constexpr std::size_t tail_frames() const noexcept;
    constexpr std::size_t practical_tail_frames() const noexcept;
    constexpr float flush_residue() const noexcept;
};
```

`svf_word_t<S>` is the sample's own type in floating point and `std::int32_t` in fixed point
(section 10.2). `Sections` is 1, 2 or 4, any other a `static_assert`.

The design holds `a1` and `a2` beside the row. A stage that is not ramping then divides nothing,
`reset()` computes nothing, and a ramp's last frame copies the design's `a1` and `a2` and does
not derive them, so a stage that has landed holds the bits of one that never moved, under any
compiler flags (section 8.2). Its size: seven words a section, the numbers and the ramp, 264 bytes
at four sections in `double`, inside the 512 a configuration may be.

`from_table()` takes rows of five and derives the two in a constant expression. Its check is
short, by 2.2's first property: each word finite, `g > 0`, `k > 0`, and in fixed point what
section 10.5 adds. A failing table does not initialise a constant, and one met at run time
reaches `check::table_rejected`, as `biquad_design`'s does.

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

`run()` is `biquad`'s in shape, in place or not, and in fixed point saturates its output alone
(section 10). The audit level checks what `biquad` checks: the indices, and on the first
call that the thread flushes subnormals to zero when `CATENAE_FLUSH_TO_ZERO` says it does.

### 4.4 Traits

`is_stage` is specialised for `svf<S, Ch, Sections>` as `biquad`'s is. `tests/q31_traits.cpp`
gains `static_assert(contract<catenae::svf<catenae::q31, 2>>(), ...)` in pull request 2.


## 5. The designer

### 5.1 The steps

`svf_design<S, Sections>::make(spec)` calls one compiled function, declared in `detail` and
defined in `src/svf_design.cpp` for each real type `R`, `float` and `double`, which fills the
sections' rows and the numbers or returns a status. It is built with contraction off, as the core
is. In `R` throughout:

1. Refuse what section 5.2 lists.
2. `g = tan(pi f)` for `f <= 1/4`, and `g = 1 / tan(pi (1/2 - f))` above it, so the argument of
   `tan` is never near its pole. The plain form in `float` is the double `g` to 2.75e-4 at its
   worst, 0.4999 of the rate, over the model's frequencies (`float`); what the second form gains
   there is measured in pull request 1, and the card states the bound across the range.
3. `A = exp(gain_db ln(10) / 40)` where the response reads the gain; `sqrt(A)` for the shelves.
4. For each section: its Q (the spec's, or 3.2's), `k`, the last section's resonance, the mixes
   by 3.1 or 3.3, then `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`.
5. The numbers: the latency by section 6, the tails by section 7.
6. In a fixed-point format, round the row to its words and refuse what section 10.5 lists; `a1`
   and `a2` are then made from the rounded `g` and `k` by the kernel's own reciprocal, so the
   design and a ramp's frames derive them one way.

It calls `tan`, `exp`, `sqrt` and `log` in `R`, a few thousand floating-point operations in all
(step 5's 67 points a section and at most 64 passes of 7.2's recurrence), and searches nothing.
Its instruction count and stack on the Cortex-M33 are measured by `bench/icount/design_main.cpp`
and the designers' probe in pull request 1 and written on the card; `biquad_design`'s card, for
comparison, states 28.2 million instructions for one cookbook section.

### 5.2 What it refuses

| Status | When |
|---|---|
| `invalid_argument` | a member the response reads is NaN or infinite; `q` not above 0 at one section |
| `out_of_range` | `frequency` below `svf_min_frequency<S>` or above `svf_max_frequency<S>`; `resonance` or `position` outside 0 to 1; `gain_db` outside -24 to +24; a row that in `S` is not finite; in fixed point, section 10.5 |
| `unsupported` | `bell`, `low_shelf` or `high_shelf` at two or four sections |

A member the response does not read is not looked at, NaN included, as `biquad_spec`'s `gain_db`
is not.

### 5.3 The frequencies

`svf_min_frequency<S>` and `svf_max_frequency<S>` are constants of `svf_design.h`, in cycles per
sample. Their values are measured before they are written, each by a test that prints the table
its comment quotes, as `min_frequency`'s is:

| S | Lowest | Highest | By |
|---|---|---|---|
| `double` | 1e-5 | 1/2 - 1e-5 | PR 1: the stage against its transfer function at the bounds |
| `float` | 1e-4, lower if the measure allows | 1/2 - 1e-4 | PR 1: the settled gain and the SNR against `double` down to 1e-5; the model holds 0.0007 dB at 1e-4 (`float`) |
| q31, Q4.27 | 1e-4 | 0.49 (`g` below 32) | PR 2; the model's error is at the output's rounding at 1e-4 (`fixed`) |
| q15 | 1e-3, lower if the measure allows | 0.49 | PR 2; the model's is at 1e-3 (`fixed`) |

The float row is section 13's open question of `PLAN.md` ("whether `svf`'s form holds it") and
its answer is recorded there when PR 1 has measured it.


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

**The nominal** is `D` at the response's reference, a closed form:

| Reference | When | One section's delay |
|---|---|---|
| DC | `n0` is not 0 | `(k - n1 / n0) / (2 g)` |
| the corner | `n0` is 0 and `n1` is not | `(2 / k - n1 n2 / (n2^2 + n1^2)) (1 + g^2) / (2 g)`; a band-pass's, `(1 + g^2) / (g k)` |
| Nyquist | both are 0 | `k g / 2` |

so a low-pass, a notch, an all-pass, a bell and the shelves are referred to DC, a band-pass to its
corner and a high-pass to Nyquist, as `biquad_design` refers them, and a morph by its numerator.
The model: at DC the form is a numeric derivative of the phase to 1.1e-5 across the designs; a
high-pass at Nyquist 0.022222 both ways; a band-pass at its corner 127.4078 both ways (`latency`).

**The deviation** is the largest `|D(x) - nominal|` over a fixed set of 67 points, `x = 0`,
`x = 2^(j/8)` for `j` from -32 to 32 (four octaves each side of the corner, eight points an
octave), and the limit at Nyquist, among those within 3 dB of the cascade's largest gain over
the same points (all of them for an all-pass, a bell and a shelf), the gain being
`((n0 - n2 x^2)^2 + n1^2 x^2) / ((1 - x^2)^2 + k^2 x^2)` a section. It is a definition over
those points, as `biquad_design`'s is over its 1,025, and not a bound over the continuum: against
200,001 points over eight decades the all-pass's is at most 1.84 % under and never over
(`latency`). The card states the definition and the battery pins that margin. D56 as first drafted
called this a closed form; its wording is corrected in this change (O5).


## 7. Tails

`tail_frames()` is the *exact* tail, zero frames after which every state is below the type's
smallest normal value from any state the type can hold; `practical_tail_frames()` is 120 dB of
decay; both as `detail/recursive_tail.h` defines them for `biquad`. `biquad_design` finds them by
multiplying the cascade's transition in. This designer bounds them from the rows.

### 7.1 One section's transition

In the stage's own states, with `a3 = g a2`, a frame of zero input is `ic' = C ic`, and a frame
of input `v0` adds `b v0`; the section's output is `c . ic + d v0`:

```
C = [ 2 a1 - 1    -2 a2   ]     b = (2 a2, 2 a3)
    [ 2 a2      1 - 2 a3  ]     c = (m1 a1 + m2 a2,  -m1 a2 + m2 (1 - a3))     d = m0 + m1 a2 + m2 a3
```

Its pole radius is `rho = sqrt((1 - g k + g^2) / (1 + g k + g^2))` for `k < 2`, and for `k >= 2`
the larger `|(1 + g L) / (1 - g L)|` over `L = (-k +- sqrt(k^2 - 4)) / 2`. `C` is a contraction in
the 2-norm; its eigenvectors' condition is `kappa = sqrt((2 + k) / |2 - k|)`; and for every `m`,
`||C^m|| <= min(kappa, (1 + sqrt(2) m) / rho) rho^m`, the second bound serving where the poles
are close to coincident (`k` near 2) and `kappa` is large.

### 7.2 The bound

Over the sections in order, with `need = nepers + ln(2) / 2` (`nepers` is ln of the ratio the
tail spans: 176.8 for float's exact tail, 13.8 for the practical one) and `decay = -ln(max rho)`,
iterate from `n = need / decay`:

```
growth(n):  drive = 0, radius = 0, worst = 0
            for each section (rho, kappa, |b|, |c|, |d|):
                kap   = min(kappa, (1 + sqrt(2) n) / rho)
                top   = max(rho, radius)
                conv  = (rho == radius) ? n / top : min(n, top / |rho - radius|) / top
                mine  = kap (1 + |b| drive conv)
                drive = |c| mine + |d| drive;  radius = top;  worst = max(worst, mine)
            return ln(worst)

n <- (need + growth(n)) / decay        until it moves by less than half a frame, at most 64 times
tail = max(ceil(n) + 1, 2 Sections)
```

`mine` bounds a section's state, in units of `top^n`, from its own start and from what the
sections before it feed it; `drive` is what it feeds the next. `|b| = 2 a2 sqrt(1 + g^2)`. The
floor of two frames a section is the deadbeat design (`g = 1`, `k = 2`, both poles at 0), whose
states are zero after two frames and whose `decay` is infinite.

Against a search that multiplies the true transition in, over 498 designs (1, 2 and 4 sections;
seven frequencies from 1e-4 to 0.49; the six responses that take no gain; Qs from 0.3 to 20 at one
section and resonances of 0, 0.5 and 0.95 at two and four), the bound is shorter in none; the exact tail is at most 1.053 times the search's and the practical one at most
1.587 times (four sections, all-pass, resonance 0.95, at 1e-4) (`tails`). A low-pass of one
section at 0.01: 3,992 frames against 3,985 exact, 340 against 332 practical. The battery holds
both sides, over a grid that adds the bell, the shelves and the morph: never shorter, and by no
more than a pinned factor longer.

Evaluated in `float`, the recurrence is rounded; the designer adds what makes the float result at
least the double one (the battery compares each float design's tails with the double design's and
with the search, and the margin it needs is found there, not assumed here).

### 7.3 The residue

`flush_residue()` is `biquad_design`'s `residue_bound<S>()` for the type: after the exact tail the
states are below the smallest normal value, and the host's flush-to-zero takes them to 0. The
stage flushes nothing a frame.

The stage reports its design's tail, which while it ramps is the design it is going to. The
states of a stage flushed mid-ramp may take longer to decay than that: by the frames of ramp left
and, where the design it is leaving decays more slowly, by that design's tail. The card states
this as a limit, with the remedy (flush after the ramp), and a test pins it (CAT-SVF-011).


## 8. The ramp

### 8.1 The law

The stage's `run()` begins by comparing the state's `goal` with the design's rows, bit for bit.
Where they differ a ramp starts: with `R = ramp_frames` of the *new* design,

- `R == 0`, or (floating point) a word of the state's row is not finite: the state's `goal` and
  `derived` become the design's and `remaining` 0. A jump.
- otherwise, for each of a section's five words, `step = (new - now) / R`, `goal = new`,
  `remaining = R`, where `now` is the word as the last frame applied it (the old goal less
  `step` times the old `remaining`, so a ramp interrupted by another starts from where it is).

Then each frame while `remaining > 0`: `remaining -= 1`; each word is `goal - step * remaining`;
and where `remaining` is still above 0, `a1 = 1 / (1 + g (g + k))` and `a2 = g a1` from the words
just made, else `a1` and `a2` are the design's. The frame is filtered with those.

This is `gain`'s ramp over five words a section. A word is computed from the goal and the frames
left and never accumulated, so the ramp's `R`-th frame applies the new design exactly, and the
state at any frame does not depend on how the frames were split among calls. The model: the last
frame's row is the goal's bit for bit (`ramp`).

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
  of the rate) and faster than linear toward half of it.
- Linear in `k` is not linear in Q: half way from Q 1 to Q 10 is Q 1.8.
- A bell or a shelf part way is a blend of two designs' rows, a filter of the family, but not the
  bell or shelf at a gain between the two.
- A change of response is a blend of mixes over the same ramp.
- `ramp_frames` is the new design's: each design says how it is arrived at.

### 8.4 What moving the design does to the states

No bound on the states under an arbitrary sequence of designs is claimed. What is measured and
pinned: a new design every 7 frames, in turn among four extremes (low-passes of Q 20 at 0.0005 and
at 0.49 of the rate, a band-pass of Q 50 at 0.2, a low-pass of Q 0.5 at 0.02), with noise in
[-1, 1] as input, gives a largest node of 13.69 at a ramp of 0 and of 1, 10.99 at 4 and 1.98 at
64 (`ramp`); the steady designs' own largest node on that input is the
reference the test prints beside them. The card states the measured figures as a limit with the
test that prints them, and that a ramp of at least the corner's period is what keeps a sweep's
states near a steady filter's.

### 8.5 Its cost

A steady frame is 2.1's kernel. A ramp frame adds, once a section and not a channel, five
multiply-subtracts, one division and one multiplication in floating point; fixed point's is
section 10.4. The compare at the head of `run()` is five words a section a call.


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

Subnormals are the host's flush-to-zero (`CATENAE_FLUSH_TO_ZERO`), checked at audit on the first
call as `biquad` checks it. A non-finite input stays in the states until `reset()`; the card says
so and says `sanitize` before the filter is the remedy, and the battery pins both.

The audio path calls no function of the maths library, and `svf.h` does not include `<cmath>`.
The link gate's probe (pull request 3) holds a `float` path with a ramp to no software double.


## 10. Fixed point

Fixed point is new design, and `PLAN.md` asks that each choice be measured before it is made. This
section is therefore a *candidate*, complete enough to be built and modelled bit for bit, with
what the model has already shown and what pull request 2 must measure first (10.8). The model's
integer kernel (`class Fixed`) is this section's.

### 10.1 Why not the biquad's ladder

`detail/iir_fixed.h` keeps a direct form's joints at the sample's precision with guard bits and
truncates once a section. This form multiplies its own states by `g`, which at 1e-4 of the rate
is 3.1e-4: an integrator whose step `g v1` is below half the state's last bit does not move, and
a filter whose states are as coarse as its samples stalls short of its input. So the states are
wider than the sample by more than `g`'s smallest value takes away.

### 10.2 The words

| | q15 | q31 | Q4.27 |
|---|---|---|---|
| state (`ic1`, `ic2`, and the nodes) | Q7.24 in `int32_t` | Q7.56 in `int64_t` | Q11.52 in `int64_t` |
| below the sample's last bit | 9 bits | 25 bits | 25 bits |
| above the format's range | 7 bits | 7 bits | 7 bits |
| `g` | Q5.26 in `int32_t` | the same | the same |
| `k`, `m0`, `m1`, `m2` | Q4.27 in `int32_t` | the same | the same |
| `a1`, `a2` | Q1.30 in `int32_t` | the same | the same |
| products | 64 bits | 96 bits, `wide_accumulator` | 96 bits |

`g` below 32 is a corner up to 0.49 of the rate (`tan(0.49 pi)` is 31.8). The mixes below 16
admit a shelf of +24 dB, whose `A^2` is 15.85. `a1` is in (0, 1), and `a2 = g a1` is at most
`1 / (2 + k)`, below 1/2, so both fit Q1.30.

The Q4.27 column is the q31 column moved four bits, so the states keep the same seven bits above
what the *format* can hold; it is not yet in the model, which runs q15 and q31.

### 10.3 The kernel

With `F` the state's fraction bits, `u = F - (the sample's fraction bits)`, and `rnd(v, n)` a
right shift by `n` rounded half up:

```
v0  = sample << u
v3  = v0 - ic2
v1  = rnd(a1 ic1 + a2 v3, 30)
v2  = ic2 + rnd(g v1, 26)
ic1 = 2 v1 - ic1
ic2 = 2 v2 - ic2
out = saturate(rnd(m0 v0 + m1 v1 + m2 v2, 27 + u))
```

Three roundings a section a frame, each of a full-width sum, half up (not `iir_fixed.h`'s
truncation toward zero: there the truncation suppresses limit cycles of a direct form; here the
question is 10.8's third). Between sections of a cascade the value stays in the state's format:
`rnd(..., 27)` and no saturation, the last section alone going down to the sample. Every shift of
a signed value is `shift_right` (DEV-007), and a state past its word wraps modulo the word,
defined on every compiler, as CAT-IIR-FIXED-003 has a joint do; the output alone saturates.

Against a double model of the design's own rounded words, with tones through low-passes and
high-passes from 1e-4 (q31) or 1e-3 (q15) to 0.4 of the rate, Q 0.7071 and 8: q15's error is
-100.1 to -106.0 dBFS rms, where rounding to 16 bits alone is -101; q31's is -196.4 to -199.2
(`fixed`). So the kernel's own roundings are below the output's in every case run.

### 10.4 The reciprocal

`a1 = 1 / (1 + g (g + k))` is needed where the design is made and on each frame of a ramp.

**Made once** (the designer, `from_table`, and a ramp's first frame): `d = 1 + g (g + k)` exactly
in Q.52 (`2^52 + (g (2 g + k)) >> 1` with `g` in Q5.26 and `k` in Q4.27); a 32-bit quotient
`r = 2^50 / (d >> 32)`, the divisor first shifted down while it exceeds 32 bits and the quotient
shifted likewise; one Newton step in exact products, `r <- (r (2^83 - d r)) >> 82`. Over 20,000
random `(g, k)` in the words' ranges it is within 1.00 LSB of Q1.30 of the exact quotient
(`fixed`). `a2 = rnd(g a1, 26)`.

**Followed through a ramp** without a divide a frame, as D56 asks: the previous frame's `a1` is
the seed and two Newton steps make this frame's. A step squares the relative error, so two steps
from a seed off by `e` leave `e^4`; the seed's error is the relative change of `d` in one frame,
so two steps reach Q1.30's last bit where `d` moves by less than 2^-8 a frame. Where a ramp is
shorter or steeper than that (the stage knows it when the ramp starts, from the two ends' `d` and
`R`), each frame is made the first way. This second way is **not yet modelled**; the first is the
fallback that is, and 10.8's fifth settles which frames take which, by its measured cost on the
soft-float M4 and on Hexagon, which has no divide instruction.

### 10.5 Headroom, and what `make()` refuses

For an input of full scale a steady section's states can reach about `(1 + g) max(1, 1/k)` full
scales on a sine at the worst frequency, and more on the worst input: a square wave at the corner
gives 10.20 where that expression is 8.25 (f 0.01, Q 8), 4.00 where it is 4.00 (f 0.25, Q 2) and
10.59 where it is 29.26 (f 0.45, Q 4) (`fixed`). The states have 7 bits above the format's range,
128 full scales.

The rule's shape: the designer computes, for each section, a bound `B_i` on its states for one
full scale *at the stage's input* (its own `(1 + g) max(1, 1/k)`, times a constant for the worst
input, times the product of the earlier sections' peak gains) and refuses with `out_of_range`
a design in which any `B_i` passes the guard. The constant and the earlier sections' gain bound
are 10.8's first measurement: the worst input to a state is the sign of its reversed impulse
response, its response the sum of magnitudes, and the test computes that sum for the grid of
designs and holds the rule above it.

For one section the set of rows the rule accepts is convex in `(g, k)`: `(1 + g) / min(1, k) <=
B` is the intersection of `1 + g <= B` and `1 + g <= B k`, both half-planes. So every frame of a
ramp between two accepted designs is itself accepted. For a cascade the rule's product is not a
half-plane, and whether a ramp between two accepted cascades can leave the set is 10.8's second.

`make()` also refuses, with `out_of_range`, a `g` of 32 or more, a `k` or a mix of magnitude 16
or more, and a `g` or `k` that rounds to 0. `from_table()` checks the same, by
`check::table_rejected` or by not compiling.

### 10.6 The designer

A fixed-point design is made in `float`: the row in `float` by section 5, rounded to the words.
`float`'s 24 bits give `g` to 6e-8 relative, which moves the corner by that fraction and nothing
else: by 2.2's second property the gain at DC, and every zero the mixes place, does not depend on
`g`'s last bits. The mixes that are exact in the formulas (0, 1, -1, -2) are exact in the words;
`-k` in a high-pass's or a notch's mix is the negation of the `k` word itself, not a second
rounding, so the numerator's zero is where the denominator's `k` puts it. The latency and tails
are the float design's, the fixed tail counted to the state's last bit as
`fixed_exact_tail_frames` counts a joint's.

The alternative is an integer designer (a table for `tan`), which costs a table and buys the last
eight bits of `g`'s precision in q31; O4 asks. Neither uses `double`.

### 10.7 The ramp's words

`step` is `std::int64_t` in fixed point and the step is the integer quotient `(new - now) / R`,
toward zero; a word is `goal - step * remaining`, narrowed, between the two ends and so inside
its type. This is `gain`'s fixed ramp exactly. Its first frame is off the line by the division's
remainder, under `R` LSBs of a 32-bit word, and its last is the goal.

### 10.8 What pull request 2 measures before it fixes anything

1. The worst-case state of each section over the design grid (the sum of magnitudes of the
   impulse response from the stage's input to each state), and from it 10.5's constant.
2. Whether a ramp between two accepted cascades stays accepted, by walking ramps between the
   grid's extremes; if not, the rule is tightened until it does or the card states the exception.
3. Zero input. In the model the output reaches 0 and stays there (2,028 frames after a tone stops
   in q15, 46,830 in q31) while the states come to rest at small nonzero values, (-36, 210) of
   Q7.24 and (1590, -658) of Q7.56, under half an output LSB (`fixed`). To measure: that the
   states are at rest and not cycling, over the grid; that no input history leaves an output
   that is not 0 after the reported tail; and whether rounding toward zero in `v1`'s line removes
   the residue at a cost in the error of 10.3.
4. The lowest frequency each format holds: the settled value of a step of 1 LSB, and the SNR of
   a tone, down the frequencies until one fails; q15 below 1e-3 in particular.
5. The reciprocal: the seeded Newton steps' error over ramps of every length, the threshold
   between the two ways, and the instruction count of each on the M4 and on Hexagon.
6. Q4.27's column, in the model first.
7. The counts on the soft-float M4, steady and ramping, at 1, 2 and 4 sections, beside `biquad`'s.

Each result is a test that prints its table and a line on the card, and the model gains a section
for each before the C++ is written.


## 11. The requirements

Two StrictDoc documents, `requirements/svf_design.sdoc` and `requirements/svf.sdoc`, each
requirement a WHEN and a THEN with its reason, cited from tests by `// @relation(CAT-...,
scope=function)`. The statements below are their content; the documents word them.

### 11.1 `CAT-SVF-DESIGN`

| Id | Statement | PR |
|---|---|---|
| 001 | Each of the ten responses at one section is its row by section 3.1: the stage's impulse response is the transfer function of 2.1 within rounding. | 1 |
| 002 | The eight responses the cookbook has are `biquad_design`'s coefficients at the same frequency, Q and gain, within a stated rounding, and the two stages' outputs agree to a stated SNR. | 1 |
| 003 | Two and four sections are 3.2: -3.0103 dB at the cutoff at resonance 0 for the low-pass and the high-pass, the sections in the stated order, the last section's `k` by the stated rule and its floor. | 1 |
| 004 | The morph is 3.3: at each corner the named response's mixes, between two the linear blend. | 1 |
| 005 | `make()` refuses what 5.2 lists with the status it lists, reads no member its response does not, and accepts the bounds at every section count. | 1 |
| 006 | A design is made in its stage's type: a `float` design's image links no software double (the link gate), and its row is the `double` design's within a stated bound across the frequencies. | 1, 3 |
| 007 | The nominal latency is the group delay at the response's reference, against a numeric derivative of the phase. | 1 |
| 008 | The deviation is section 6's definition, and against a dense search is under by no more than a pinned margin. | 1 |
| 009 | Each tail is never shorter than the frame counted by multiplying the true transition in, and longer by no more than a pinned factor; a float design's is never shorter than the double's. | 1 |
| 010 | `from_table()` accepts a table `make()` gave, bit for bit, and refuses a word that is not finite or a `g` or `k` not above 0: in a constant it does not compile, at run time `check::table_rejected`. | 1 |
| 011 | The spec and the design have a `constexpr` setter for each member and are aggregates or trivially copyable as CAT-STAGE-015 asks. | 1 |
| 012 | The frequency bounds are what their tests print: at the lowest, the stated gain and SNR hold; the card's table is the test's. | 1, 2 |
| 013 | In fixed point the rounded row's exact mixes are exact and `-k` is the `k` word's negation: a high-pass's and a band-pass's output from a constant input, and a low-pass's settled value, are exact. | 2 |
| 014 | In fixed point `make()` refuses what 10.5 lists, and no accepted design's state leaves its word on that design's worst input. | 2 |
| 015 | The reciprocal is within its stated bound of the exact quotient over the words' ranges. | 2 |

### 11.2 `CAT-SVF`

| Id | Statement | PR |
|---|---|---|
| 001 | The stage meets the stage contract: the generic harness (reset ignores storage, counts exact, the arrival numbers, chunking bit-exact) in every format it runs in. | 1, 2 |
| 002 | A frame is section 2.1's kernel: against a reference written in the test, bit for bit with contraction off. | 1 |
| 003 | Channels are independent and a cascade is its sections in series. | 1 |
| 004 | The settled gain of a low-pass from a step is within the stated bound of unity down to the format's lowest frequency, at 0, -40 and -80 dBFS; the same table for `biquad` is printed beside it. | 1 |
| 005 | A design set between calls is ramped to by 8.1: each frame's row is `goal - step * remaining`, checked frame by frame against a reference that holds the formula. | 1 |
| 006 | The ramp's last frame and every frame after apply the new design exactly: the stage's output from then on is bit for bit that of a stage whose state was copied at that frame and whose design never moved. | 1 |
| 007 | A ramp of 0 jumps, and so does a state whose row holds a word that is not finite. | 1 |
| 008 | A ramping stage is chunk-invariant: any split of the frames, a split inside the ramp and a design set mid-ramp included, gives the same bits. | 1 |
| 009 | A redesign's transient is measured: the largest output step and the energy outside the two designs' responses for a ramp of 0, 1 corner period and 10, beside `biquad`'s step for the same pair; the card quotes the test. | 1 |
| 010 | The fastest sweep's states are bounded by the figure the card states (8.4), by the test that prints it. | 1 |
| 011 | After `tail_frames()` of zero input a steady stage's states are below the residue, and the card's limit for a stage flushed mid-ramp holds. | 1 |
| 012 | A non-finite input stays until `reset()`, and `sanitize` before the stage keeps it out. | 1 |
| 013 | At audit, a thread that does not flush subnormals where the build says it does reaches `check::flush_to_zero` on the first call. | 1 |
| 014 | `svf` has `design_type`, `design()`, `set_design()` and a static `make()` that is the designer's (CAT-STAGE-014, 017). | 1 |
| 015 | In fixed point the stage is the double model of its own rounded words within the stated floor, in each format. | 2 |
| 016 | In fixed point the output from zero input is 0 after the reported tail and stays 0, from any history the test can make. | 2 |
| 017 | In fixed point a state past its word wraps modulo the word and the output alone saturates. | 2 |
| 018 | In fixed point the ramp is 10.7 and 10.4: its words by the integer formula, its reciprocal within the stated bound on every frame, its last frame the design's. | 2 |

Numbers "stated" are filled in by the pull request that measures them and are then the card's.


## 12. The battery

`tests/test_svf_design.cpp` and `tests/test_svf.cpp`, in an image of their own,
`catenae_tests_svf`, as the converters' and the analyzers' are (the M55's code and ITCM bound
each image), listed in `tests/CMakeLists.txt` and found by waf's glob. `CATENAE_TEST_EMULATED` thins the grids under QEMU as it does elsewhere. Also:

- `tests/test_designs.cpp`: `svf_spec<float>` and `svf_design<float, 2>` in
  `all_have_the_surface<...>`, a `with_...` constant block, and
  `make_is_the_designers<svf<float, 2, 1>>(good, bad)`.
- `tests/compile_fail/svf_table_unstable.cpp` (a table with `k` of 0; expects `check_failed`), and
  until pull request 2 `svf_fixed_run.cpp` (a q31 stage's `run`; expects the `static_assert`'s
  words), each with its control.
- `tests/q31_traits.cpp` in pull request 2.
- The instruments are `tests/support/catenae_test/analysis.h`'s (`fit_sine`, `snr_db`); a
  reference kernel and a transition-multiplying tail search are written in the test file, in
  `double`, and are the model's `run()` and `true_tail()` again in C++.

What each test file holds, by requirement:

| Test | Requirements | How |
|---|---|---|
| `Responses` | DESIGN-001, 004 | impulse response against 2.1's biquad run in `double`; the morph's corners and midpoints |
| `Cookbook` | DESIGN-002 | `svf` and `biquad` side by side on noise, each of the eight, three frequencies, three Qs, gains of -12 and +12 |
| `Cascade` | DESIGN-003 | `fit_sine` at the cutoff; the rows' Qs; the resonance's floor |
| `Rejects` | DESIGN-005 | a table of specs and the status each must give |
| `FloatAgainstDouble` | DESIGN-006, 012; SVF-004 | rows across a log grid of frequencies; the settled-gain table, printed |
| `Latency` | DESIGN-007, 008 | numeric derivative of the phase of 2.1's transfer function; a dense search |
| `Tails` | DESIGN-009; SVF-011 | the search; then the stage itself run to its tail from the largest states |
| `Table` | DESIGN-010 | `from_table(make().rows())` and the refusals |
| `Kernel`, `Channels` | SVF-002, 003 | a reference in the test |
| `Harness` | SVF-001 | `reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`, `chunking_is_bit_exact`, steady and ramping |
| `Ramp`, `Lands`, `Jumps`, `RampChunks` | SVF-005 to 008 | a reference that holds the formula; a state copied at the landing frame |
| `Transient`, `FastestSweep` | SVF-009, 010 | measured and printed, beside `biquad` |
| `NonFinite`, `FlushToZero` | SVF-012, 013 | as `biquad`'s are |
| the fixed-point tests | DESIGN-013 to 015; SVF-015 to 018 | pull request 2, after 10.8 |

Every number a card quotes is a line one of these prints, with the command that runs it.


## 13. The model

`docs/sketches/svf/model.py` is throwaway evidence, as `docs/sketches/config-state/` is: numpy
alone, nothing built from it, excluded from the checks. `python3 docs/sketches/svf/model.py` runs
all six sections in about half a minute; a section's name runs it alone.

| Section | What it shows | Where it is used |
|---|---|---|
| `responses` | the kernel is its transfer function; eight responses are the cookbook's; -3.0103 dB at 1, 2 and 4 sections; the morph's mixes | 2.1, 3 |
| `tails` | section 7's bound against a search over 498 designs: never shorter, by how much longer | 7.2 |
| `latency` | the nominal's closed forms against a numeric derivative; 67 points against 200,001 | 6 |
| `ramp` | the last frame is the goal's bits; a row half way is stable; the fastest sweep's largest node | 8 |
| `float` | `tan` in single precision; the settled gain of this form and of the direct form from a step | 2.2, 5.3 |
| `fixed` | the reciprocal; q15 and q31 against a double model of their words; steps; zero input; a square wave's states | 10 |

When the C++ battery holds a result the model's section is no longer the evidence for it, and
when CS is done the model stays as the sketch it is or is removed with the trial, the
maintainer's choice.


## 14. The four pull requests

Each ends with its battery green on every leg, both levels, and its numbers on its cards from
the run that measured them. The scripts of `CLAUDE.md`'s list are run before each push:
`check_layout.py`, `check_guards.py`, `check_umbrella.py`, `check_detail.py`,
`check_requirements.py`, `check_budgets.py`, `check_suppressions.py`, `scripts/tidy.sh`,
`check_naming.py` and `check_shifts.py`.

### 14.1 The design and the stage, in `float` and `double`

In this order, each step compiling and tested before the next:

1. `include/catenae/detail/svf_kernel.h`: `svf_frame`; the row and word aliases.
2. `include/catenae/svf_design.h`: `svf_response`, `svf_spec<S>` with its setters, `svf_numbers`,
   `svf_row<S>`, `svf_design<S, Sections>` with `from_table()` and the declaration of the
   compiled designer; `svf_min_frequency`, `svf_max_frequency`. Its card in the moved form.
3. `src/svf_design.cpp`: the designer for `float` and `double` (rows, latency, tails), found by
   CMake's, waf's and the amalgamation's globs.
4. `tests/test_svf_design.cpp`, the image `catenae_tests_svf` in `tests/CMakeLists.txt`,
   `tests/compile_fail/svf_table_unstable.cpp`.
5. `include/catenae/svf.h`: the stage, steady first, then the ramp. Its card in the moved form.
6. `tests/test_svf.cpp`; `tests/test_designs.cpp`'s three additions;
   `tests/compile_fail/svf_fixed_run.cpp`.
7. `requirements/svf_design.sdoc`, `requirements/svf.sdoc`; the tests' `@relation` lines.
8. `include/catenae/catenae.h` (two includes, in order); `docs/contracts/glossary.md` rows for
   *row*, *mix* and *morph* if the pages use them in a fixed sense, and the guide's Glossary page
   with them.
9. `NOTICE.md`: the trial's "Throwaway" rows for `svf` replaced by what is carried (3.2's
   spread, 3.3's morph, as ideas, with `a2b2260`).
10. `bench/icount/design_main.cpp` gains `svf`'s `make()` in `float` and `double` and the
    designers' probe its stack, so the card's cost row is a measured one; their baselines are
    taken from the Bench run and named in `bench/README.md`.
11. The trial: `trial/taptools/svf.h`, its tests and its comparison scenarios removed, with their
    lines in `trial/CMakeLists.txt`; `trial/README.md` keeps T4, T8, T11 and T14 and says where
    they went.
12. `PLAN.md`: section 13's question on low-frequency gain answered with the measured table; the
    CS row's first part marked done; `CLAUDE.md`'s CS paragraph and "Where things are".

Exit: 11.1's 001 to 012 and 11.2's 001 to 014 each cited by a passing test in `float` and
`double`; the measured `svf_min_frequency<float>`; `make()`'s instruction count and stack on the
design's card, from the run that measured them.

### 14.2 Fixed point

1. The model's new sections for 10.8, and this document's section 10 rewritten from candidate to
   decision, the maintainer reading it before the C++ (it is where D47's "new design" is spent).
2. `detail/svf_kernel.h`: the integer kernel and the reciprocal, over `detail/iir_fixed.h`'s
   `wide_accumulator` and `detail/shift.h`.
3. `svf_design.h` and `src/svf_design.cpp`: the words, the rounding, the refusals, the fixed
   tails. `svf.h`: the integer ramp. `svf_fixed_run.cpp` removed.
4. The tests of 11.1's 013 to 015 and 11.2's 015 to 018, the harness in q15, q31 and Q4.27,
   `tests/q31_traits.cpp`.
5. The requirements' documents, the cards' fixed-point rows with their floors, `PLAN.md` and
   `CLAUDE.md`.

Exit: every requirement cited in every format; the floors on the card from the tests that print
them; the counts on the soft-float M4 recorded by the leg that ran them.

### 14.3 The harness and the pages

1. `bench/icount/svf_main.cpp` and its `catenae_add_icount` lines: steady and ramping, 1, 2 and 4
   sections, `float` and q31, two channels, beside `biquad`'s scenarios; `design_main.cpp` gains
   the fixed-point `make()` beside pull request 1's two.
2. `bench/probe/`: a size probe and the link gate's `svf` set
   (`link_gate.SvfImageHasNoSoftwareDouble`), with their entries in `scripts/ceilings.py`'s
   `PROBES` and in `bench/ceilings.json`.
3. `bench/baselines.json` and `bench/ceilings.json` from the Bench run that measured them, named
   in `bench/README.md`; the cards' cost rows from the same run.
4. `examples/filter_sweep.cpp`: a filter whose cutoff a control thread sweeps by posting designs
   through a mailbox, the audio thread ramping to each; `catenae_add_example` and waf's table; it
   prints `CATENAE_EXAMPLE_DONE ok=1`, and keeps to the public surface and the shortest forms.
5. `capi/filter_sweep.cpp`, its section in `capi/catenae_manifest.h`, `capi/exports.txt`, the
   battery's and the C11 consumer's rows; `docs/contracts/c_abi.md`.
6. `notebooks/filter_sweep.ipynb`, executed: the ten responses against scipy's `freqz` of 2.1's
   biquad, a sweep's spectrogram with a ramp and without, the low-frequency gain table in `float`.
7. `guide/src/a_filter_that_moves.md` and its line in `SUMMARY.md`, written by a spawned agent on
   the Fable model (D53) from the example, the cards and the contract pages, within 1,600 words,
   its last line linking the notebook.

Exit: the ratchet and the ceilings green on their six keys; the site built with the page, the
notebook and the requirements' results.

### 14.4 A cutoff at signal rate

Not designed here. It waits on the control input of `PLAN.md` section 13, and its first act is
the measurement the CS row names: what the control channel carries (`g` itself, a frequency
through `tan` in the sample's type, or through a fit `tools/tablegen` writes), by the ratchet. The
kernel of 2.1 is already the form it needs: `g` a frame, `a1` and `a2` derived a frame, which is a
ramp frame's work, so this design leaves room for it and promises nothing of it.


## 15. What is open

For the maintainer. Each has what this document assumes until he says otherwise.

| | Question | Assumed here |
|---|---|---|
| O1 | The responses' names. Simper's (`bandpass`, `bell`, `peak`) or `biquad_response`'s where the response is the same (`bandpass_skirt`, `peaking`), leaving `peak` for the one that is only Simper's, beside `peaking`. And whether a band-pass of 0 dB peak (`m1 = k`), which `biquad` has, is an eleventh. | Simper's names, ten responses, the table of 3.1 saying which cookbook response each is. The other choice is a rename and no change of design. |
| O2 | `q` and `resonance` in one spec, each read at the section counts it applies to. | As written (4.1, 3.2). The alternative is that two and four sections read `q` as the last section's Q and there is no `resonance`. |
| O3 | A bell or a shelf at two or four sections. | `make()` returns `unsupported`. It cannot be a compile-time refusal while the response is a run-time value. |
| O4 | The type a fixed-point design is made in. | `float` (10.6). D56 says "the stage's type", which for an integer stage needs this reading or an integer designer with a `tan` table. |
| O5 | D56's "closed forms". The nominal latency is one; the deviation is a rational function at 67 fixed points; the tails are a recurrence of at most 64 passes. None searches, which was the point. | D56's sentence is reworded in this change to say that, still *proposed*. |
| O6 | `svf_spec<S>` a template in the designer's type (4.1), where `biquad_spec` is one type in `double`. | A template: it is what "links no software double" costs. |
| O7 | The design holds `a1` and `a2` beside the five (4.2). D56 says the design holds "`g`, `k` and three output mixes". | It holds seven; the two are derived and `from_table()` takes five. |
| O8 | The model when CS is done: kept as a sketch or removed. | Kept until pull request 2 has used it, then his choice. |
| O9 | The control input (`PLAN.md` section 13), which pull request 4 waits on. | Nothing; the first three do not depend on it. |


## 16. What would stop the work

Each is a place to stop and report, not to redesign in passing.

- **`float` does not hold its gain below 1e-3 in C++ as it does in the model.** Then section 13's
  answer is "no", `svf_min_frequency<float>` is where it does hold, and D56's premise for a float
  designer is weaker than stated.
- **The tail bound is shorter than the search for some design the model's grid missed.** A tail
  shorter than the truth breaks a chain's flush. The battery's grid is wider than the model's; a
  failure there is fixed in the bound's derivation, not by a margin.
- **A `float` designer cannot be kept from software double** on a core without a
  double-precision unit (a `libm` single-precision routine that calls a double one). The link
  gate will say; the remedy is the designer's own `tan` and `exp` in `float`, which is a larger
  change and the maintainer's to weigh.
- **Fixed point's zero-input states cycle**, or a cascade's ramp leaves the accepted set (10.8's
  second and third). Either changes 10.3 or 10.5, and section 10 is rewritten before code.
- **The seeded reciprocal's threshold makes most real ramps take the divide.** Then D56's "without
  a divide a frame" holds only for long ramps and its sentence says so, or another way is found.
